/* Render the actual application UI, descriptors and RGB565 frames on a host.
 * This is layout/decoder validation, never a claim about device performance. */
#include "taku_ui.h"
#include "taku_assets.h"
#include "bsp_display_rounding.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SCREEN_W = 240, SCREEN_H = 320, RADIUS = 30 };
static uint16_t s_screen[SCREEN_W * SCREEN_H];
static uint32_t s_draw[SCREEN_W * 20 * 2 / 4];

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    const unsigned width = (unsigned)lv_area_get_width(area);
    const unsigned stride = lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_RGB565);
    for (int y = area->y1; y <= area->y2; ++y) {
        for (int x = area->x1; x <= area->x2; ++x) {
            uint16_t color;
            memcpy(&color, pixels + (y - area->y1) * stride + (x - area->x1) * 2, 2);
            if (bsp_display_pixel_outside_rounded_rect(x, y, SCREEN_W, SCREEN_H, RADIUS)) color = 0;
            s_screen[y * SCREEN_W + x] = color;
        }
    }
    lv_display_flush_ready(display);
}

static void write_ppm(const char *directory, const char *name) {
    char path[4096];
    const int length = snprintf(path, sizeof(path), "%s/%s.ppm", directory, name);
    assert(length > 0 && (size_t)length < sizeof(path));
    FILE *out = fopen(path, "wb");
    if (!out) { perror(path); exit(1); }
    fprintf(out, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for (unsigned i = 0; i < SCREEN_W * SCREEN_H; ++i) {
        const unsigned color = s_screen[i];
        const uint8_t rgb[] = {
            (uint8_t)(((color >> 11) & 31) * 255 / 31),
            (uint8_t)(((color >> 5) & 63) * 255 / 63),
            (uint8_t)((color & 31) * 255 / 31),
        };
        assert(fwrite(rgb, 1, 3, out) == 3);
    }
    assert(fclose(out) == 0);
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "Usage: %s OUTPUT_DIRECTORY\n", argv[0]); return 2; }
    lv_init();
    assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 5);
    lv_display_t *display = lv_display_create(SCREEN_W, SCREEN_H);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, s_draw, NULL, sizeof(s_draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    assert(taku_assets_valid());
    assert(taku_assets_frame(TAKU_FRAME_COUNT) == NULL);
    assert(taku_ui_create());
    taku_state_t state;
    taku_state_init(&state, 0);
    for (unsigned i = 0; i < TAKU_FRAME_COUNT; ++i) {
        const uint32_t ms = (i * 1000u + TAKU_FPS - 1) / TAKU_FPS;
        taku_state_tick(&state, ms);
        assert(state.frame == i);
        taku_ui_update(&state, 86, true);
        lv_refr_now(display);
        char name[32];
        snprintf(name, sizeof(name), "ui-%02u", i);
        write_ppm(argv[1], name);
    }
    taku_state_input(&state, TAKU_INPUT_TOGGLE, 6000);
    taku_ui_update(&state, -1, true);
    lv_refr_now(display);
    write_ppm(argv[1], "ui-paused");
    taku_ui_update(&state, -1, false);
    lv_refr_now(display);
    write_ppm(argv[1], "ui-keys-unavailable");
    // Exercise recreation after deleting the active application screen.
    taku_ui_destroy();
    assert(taku_ui_create());
    taku_ui_update(&state, 100, true);
    lv_refr_now(display);
    write_ppm(argv[1], "ui-recreated");
    taku_ui_destroy();
    lv_deinit();
    puts("Taku LVGL preview: PASS (72 frames, degraded states, screen recreation)");
    return 0;
}
