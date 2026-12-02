// Poke Robotics offline badge. One application owner handles input and LVGL updates;
// the battery worker does I2C separately so a slow/absent gauge cannot stall frames.
#include "bsp_i2c.h"
#include "bsp_display.h"
#include "bsp_button.h"
#include "bsp_battery.h"
#include "bsp_pins.h"
#include "key_guard.h"
#include "turntable_state.h"
#include "turntable_ui.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdatomic.h>
#include <string.h>

static const char *TAG = "poke_robotics";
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
static turntable_state_t s_state;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// Validate and select the game from the application worker. The button timer
// callback only queues input. On a missing or damaged game the badge stays usable.
static esp_err_t launch_pokewalk(void) {
    const esp_partition_t *game = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                       ESP_PARTITION_SUBTYPE_APP_OTA_0, "pokewalk");
    if (!game) return ESP_ERR_NOT_FOUND;
    esp_app_desc_t desc;
    esp_err_t err = esp_ota_get_partition_description(game, &desc);
    if (err != ESP_OK) return err;
    if (strncmp(desc.project_name, "PokeWalk", sizeof(desc.project_name)) != 0) {
        return ESP_ERR_INVALID_VERSION;
    }
    err = esp_ota_set_boot_partition(game);
    if (err == ESP_OK) esp_restart();
    return err;
}

static void app_task(void *arg) {
    (void)arg;
    int battery_percent = -1;
    unsigned backlight = 75;
    uint32_t next_diagnostics = now_ms();
    for (;;) {
        app_event_t input;
        const TickType_t wait = pdMS_TO_TICKS(turntable_state_animating(&s_state) ? 20 : 100);
        if (xQueueReceive(s_input_queue, &input, wait) == pdTRUE) {
            if (input.kind == APP_BATTERY) battery_percent = input.battery_percent;
            else turntable_state_button(&s_state, input.button, input.event, now_ms());
        }
        const uint32_t now = now_ms();
        turntable_state_tick(&s_state, now);
        const unsigned brightness = turntable_state_backlight(&s_state, now);
        if (brightness != backlight) {
            bsp_display_backlight((uint8_t)brightness);
            backlight = brightness;
        }
        if (bsp_lvgl_lock(20)) {
            if (!s_state.intro_ms) turntable_ui_finish_intro();
            turntable_ui_update(&s_state, battery_percent, s_input_ready);
            bsp_lvgl_unlock();
        }
        if (s_state.game_status == TURNTABLE_GAME_OPENING) {
            const esp_err_t err = launch_pokewalk();
            ESP_LOGE(TAG, "Cannot start PokeWalk: %s", esp_err_to_name(err));
            s_state.game_status = TURNTABLE_GAME_UNAVAILABLE;
        }
        if ((uint32_t)(now - next_diagnostics) >= 60000) {
            next_diagnostics = now;
            ESP_LOGI(TAG, "frame=%u playing=%d free=%u min=%u largest=%u page=%u",
                     (unsigned)s_state.frame, turntable_state_animating(&s_state),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)s_state.page);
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
    if (key_guard_consume(&s_key_guard, btn, ev == BSP_BTN_END, esp_timer_get_time())) {
        return;
    }
    if (!s_input_ready || !s_input_queue) return;
    // Only the classified click acts. PRESS wakes and END closes the entire gesture.
    if (ev == BSP_BTN_RELEASE || ev == BSP_BTN_LONG) return;
    const app_event_t input = { .kind = APP_KEY, .button = btn, .event = ev };
    (void)xQueueSend(s_input_queue, &input, 0);
}

void app_main(void) {
    ESP_LOGI(TAG, "POKE ROBOTICS: profile / contact / robot / PokeWalk / offline");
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
    if (!bsp_lvgl_lock(1000)) {
        ESP_LOGE(TAG, "Display lock unavailable at startup");
        return;
    }
    const bool created = turntable_ui_create();
    turntable_state_startup(&s_state, now_ms());
    if (created) turntable_ui_update(&s_state, -1, false);
    bsp_lvgl_unlock();
    if (!created) {
        ESP_LOGE(TAG, "Invalid wave or heart frame pack");
        return;
    }
    bsp_display_backlight(75);

    s_input_queue = xQueueCreate(INPUT_QUEUE_DEPTH, sizeof(app_event_t));
    if (!s_input_queue || xTaskCreate(app_task, "turntable_app", 4096, NULL, 4, NULL) != pdPASS) {
        if (s_input_queue) vQueueDelete(s_input_queue);
        s_input_queue = NULL;
        if (bsp_lvgl_lock(1000)) {
            turntable_ui_finish_intro();
            bsp_lvgl_unlock();
        }
        ESP_LOGE(TAG, "Application worker unavailable; retaining the initial view");
        return;
    }
    const esp_err_t buttons = bsp_button_init(on_key, NULL);
    if (buttons == ESP_OK) {
        if (key_guard_is_armed(&s_key_guard)) {
            key_guard_sync_released(&s_key_guard,
                                    bsp_button_read_mv() >= BSP_BTN_MV_RELEASED_MIN);
        }
        s_input_ready = true;
    } else {
        ESP_LOGW(TAG, "Buttons unavailable: %s; the profile remains on display",
                 esp_err_to_name(buttons));
    }
    if (i2c == ESP_OK && xTaskCreate(battery_task, "turntable_battery", 3072, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Battery worker unavailable; showing --%%");
    }
    ESP_LOGI(TAG, "Badge keys: OK card, DOWN wave, UP heart, double UP PokeWalk");
}
