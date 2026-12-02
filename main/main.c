// Taku's offline turntable. One application owner handles input and LVGL updates;
// the battery worker does I2C separately so a slow/absent gauge cannot stall frames.
#include "bsp_i2c.h"
#include "bsp_display.h"
#include "bsp_button.h"
#include "bsp_battery.h"
#include "bsp_pins.h"
#include "key_guard.h"
#include "taku_state.h"
#include "taku_ui.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdatomic.h>

static const char *TAG = "taku";
#define INPUT_QUEUE_DEPTH 12
#define KEY_GUARD_MAX_US (10LL * 1000 * 1000)

typedef enum { APP_KEY, APP_BATTERY } app_event_kind_t;
typedef struct {
    app_event_kind_t kind;
    bsp_btn_t button;
    bsp_btn_ev_t event;
    int battery_percent;
} app_event_t;

static QueueHandle_t s_input_queue;
static atomic_bool s_input_ready;
static key_guard_t s_key_guard;
static taku_state_t s_state;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void process_key(const app_event_t *input, uint32_t now) {
    if (input->event == BSP_BTN_PRESS) {
        taku_state_input(&s_state, TAKU_INPUT_PRESS, now);
    } else if (input->event == BSP_BTN_LONG) {
        taku_state_input(&s_state, input->button == BSP_BTN_OK ?
                         TAKU_INPUT_RESET : TAKU_INPUT_NOOP, now);
    } else if (input->event == BSP_BTN_CLICK || input->event == BSP_BTN_DOUBLE) {
        const bool twice = input->event == BSP_BTN_DOUBLE;
        switch (input->button) {
            case BSP_BTN_UP:
                taku_state_input(&s_state, twice ? TAKU_INPUT_PREVIOUS_DOUBLE :
                                 TAKU_INPUT_PREVIOUS, now);
                break;
            case BSP_BTN_DOWN:
                taku_state_input(&s_state, twice ? TAKU_INPUT_NEXT_DOUBLE :
                                 TAKU_INPUT_NEXT, now);
                break;
            case BSP_BTN_OK:
                // The driver emits DOUBLE instead of CLICK for a quick pair;
                // toggle once, rather than silently cancelling two toggles.
                taku_state_input(&s_state, TAKU_INPUT_TOGGLE, now);
                break;
            default:
                break;
        }
    }
}

static void app_task(void *arg) {
    (void)arg;
    int battery_percent = -1;
    unsigned backlight = 75;
    uint32_t next_diagnostics = now_ms();
    for (;;) {
        app_event_t input;
        const TickType_t wait = pdMS_TO_TICKS(s_state.playing ? 20 : 100);
        if (xQueueReceive(s_input_queue, &input, wait) == pdTRUE) {
            if (input.kind == APP_BATTERY) battery_percent = input.battery_percent;
            else process_key(&input, now_ms());
        }
        const uint32_t now = now_ms();
        taku_state_tick(&s_state, now);
        const unsigned brightness = taku_state_backlight(&s_state, now);
        if (brightness != backlight) {
            bsp_display_backlight((uint8_t)brightness);
            backlight = brightness;
        }
        if (bsp_lvgl_lock(20)) {
            taku_ui_update(&s_state, battery_percent, s_input_ready);
            bsp_lvgl_unlock();
        }
        if ((uint32_t)(now - next_diagnostics) >= 60000) {
            next_diagnostics = now;
            ESP_LOGI(TAG, "frame=%u playing=%d free=%u min=%u largest=%u",
                     (unsigned)s_state.frame, s_state.playing,
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        }
    }
}

static void battery_task(void *arg) {
    (void)arg;
    const esp_err_t init = bsp_battery_init();
    if (init != ESP_OK) {
        ESP_LOGW(TAG, "Battery unavailable: %s", esp_err_to_name(init));
    }
    for (;;) {
        const app_event_t event = { .kind = APP_BATTERY,
                                   .battery_percent = bsp_battery_soc() };
        (void)xQueueSend(s_input_queue, &event, pdMS_TO_TICKS(20));
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

// Callback runs on the shared esp_timer task. Enqueue only, never draw or read I2C.
static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user) {
    (void)user;
    if (key_guard_consume(&s_key_guard, ev == BSP_BTN_RELEASE, esp_timer_get_time())) {
        return;
    }
    if (!s_input_ready || !s_input_queue) return;
    // RELEASE is used only by the deep-sleep guard, never as a UI action.
    if (ev == BSP_BTN_RELEASE) return;
    const app_event_t input = { .kind = APP_KEY, .button = btn, .event = ev };
    (void)xQueueSend(s_input_queue, &input, 0);
}

void app_main(void) {
    ESP_LOGI(TAG, "Taku turntable: 72 views / 12 FPS / offline");
    const uint32_t wake_causes = esp_sleep_get_wakeup_causes();
    if (wake_causes & (1u << ESP_SLEEP_WAKEUP_GPIO)) {
        key_guard_arm(&s_key_guard, esp_timer_get_time(), KEY_GUARD_MAX_US);
    }
    const esp_err_t i2c = bsp_i2c_init();
    if (i2c != ESP_OK) ESP_LOGW(TAG, "I2C unavailable: %s", esp_err_to_name(i2c));
    if (bsp_display_init() != ESP_OK || !bsp_lvgl_init()) {
        ESP_LOGE(TAG, "Display unavailable; check SPI MOSI=%d CLK=%d CS=%d DC=%d BL=%d",
                 BSP_LCD_MOSI, BSP_LCD_SCLK, BSP_LCD_CS, BSP_LCD_DC, BSP_LCD_BL);
        return;
    }
    taku_state_init(&s_state, now_ms());
    if (!bsp_lvgl_lock(1000)) {
        ESP_LOGE(TAG, "Display lock unavailable at startup");
        return;
    }
    const bool created = taku_ui_create();
    if (created) taku_ui_update(&s_state, -1, false);
    bsp_lvgl_unlock();
    if (!created) {
        ESP_LOGE(TAG, "Taku frame asset invalid; expected 72 x 160 x 216 RGB565");
        return;
    }
    bsp_display_backlight(75);

    s_input_queue = xQueueCreate(INPUT_QUEUE_DEPTH, sizeof(app_event_t));
    if (!s_input_queue) {
        ESP_LOGE(TAG, "Input queue allocation failed; retaining the front view");
        return;
    }
    if (xTaskCreate(app_task, "taku_app", 4096, NULL, 4, NULL) != pdPASS) {
        vQueueDelete(s_input_queue);
        s_input_queue = NULL;
        ESP_LOGE(TAG, "Application task allocation failed; retaining the front view");
        return;
    }
    const esp_err_t buttons = bsp_button_init(on_key, NULL);
    if (buttons == ESP_OK) {
        if (s_key_guard.armed) {
            key_guard_sync_released(&s_key_guard,
                                    bsp_button_read_mv() >= BSP_BTN_MV_RELEASED_MIN);
        }
        s_input_ready = true;
    } else {
        ESP_LOGW(TAG, "Buttons unavailable: %s; automatic rotation remains active",
                 esp_err_to_name(buttons));
    }
    if (i2c == ESP_OK && xTaskCreate(battery_task, "taku_battery", 3072, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Battery worker unavailable; showing --%%");
    }
    ESP_LOGI(TAG, "UP/DOWN: view; OK: pause/play; hold OK: front + play");
}
