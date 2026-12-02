/* Render the actual application UI, descriptors and RGB565 frames on a host.
 * This is layout/decoder validation, never a claim about device performance. */
#include "turntable_ui.h"
#include "turntable_assets.h"
#include "poke_brand_assets.h"
#include "bsp_display_rounding.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    SCREEN_W = 240, SCREEN_H = 320, RADIUS = 30,
    STAGE_X = (SCREEN_W - TURNTABLE_FRAME_WIDTH) / 2, STAGE_Y = 42,
    PROFILE_Y = 6, PROFILE_HEIGHT = 284,
    CONTACT_Y = 46, CONTACT_HEIGHT = 244,
    // How long the preview wearer waits between completed navigation clicks.
    PROFILE_VIEW_MS = 1600, CONTACT_VIEW_MS = 2300, PROFILE_RETURN_MS = 900,
};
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

static void check_labels_fit(lv_obj_t *parent) {
    for (unsigned i = 0; i < lv_obj_get_child_count(parent); ++i) {
        lv_obj_t *label = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) continue;
        if (!lv_obj_check_type(label, &lv_label_class)) {
            check_labels_fit(label);
            continue;
        }
        lv_point_t size;
        lv_text_get_size(&size, lv_label_get_text(label), lv_obj_get_style_text_font(label, 0),
                         lv_obj_get_style_text_letter_space(label, 0), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x > lv_obj_get_content_width(label)) {
            fprintf(stderr, "Clipped label '%s' needs %d pixels\n", lv_label_get_text(label), (int)size.x);
            abort();
        }
    }
}

static void write_ppm(const char *directory, const char *name) {
    check_labels_fit(lv_screen_active());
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

static void check_brand_mark(const lv_image_dsc_t *mark, int left, int top) {
    const uint16_t pink = lv_color_to_u16(lv_color_hex(0xF7C9D7));
    const uint16_t background = s_screen[top * SCREEN_W + left - 1];
    unsigned solid = 0;
    assert(mark->header.cf == LV_COLOR_FORMAT_A8);
    for (unsigned y = 0; y < mark->header.h; ++y) {
        const uint8_t *alpha = mark->data + y * mark->header.stride;
        const uint16_t *drawn = s_screen + (top + y) * SCREEN_W + left;
        for (unsigned x = 0; x < mark->header.w; ++x) {
            if (alpha[x] == 0) assert(drawn[x] == background);
            if (alpha[x] == 255) {
                assert(drawn[x] == pink);
                ++solid;
            }
        }
    }
    assert(solid > mark->header.w * mark->header.h / 8);
}

static void check_intro(lv_display_t *display) {
    lv_refr_now(display);
    const int left = (SCREEN_W - poke_brand_splash.header.w) / 2;
    const int top = (SCREEN_H - poke_brand_splash.header.h) / 2;
    check_brand_mark(&poke_brand_splash, left, top);
    const uint16_t background = s_screen[SCREEN_W / 2];
    for (int y = 0; y < SCREEN_H; ++y) {
        for (int x = 0; x < SCREEN_W; ++x) {
            if (x >= left && x < left + poke_brand_splash.header.w &&
                y >= top && y < top + poke_brand_splash.header.h) continue;
            const uint16_t expected = bsp_display_pixel_outside_rounded_rect(x, y, SCREEN_W, SCREEN_H, RADIUS)
                                      ? 0 : background;
            assert(s_screen[y * SCREEN_W + x] == expected);
        }
    }
}

// These uncompressed reference frames are read only by the desktop verifier.
enum { FRAME_PIXELS = TURNTABLE_FRAME_WIDTH * TURNTABLE_FRAME_HEIGHT };
static uint16_t s_wave[TURNTABLE_FRAME_COUNT][FRAME_PIXELS];
static uint16_t s_heart[TURNTABLE_HEART_FRAME_COUNT][FRAME_PIXELS];
static uint16_t s_pulse[TURNTABLE_PULSE_FRAME_COUNT][TURNTABLE_PULSE_WIDTH * TURNTABLE_PULSE_HEIGHT];
enum { TRIGGER_FRAME = TURNTABLE_FRAME_COUNT - TURNTABLE_FPS };

static void read_reference(const char *path, void *frames, size_t bytes) {
    FILE *raw = fopen(path, "rb");
    if (!raw) { perror(path); exit(1); }
    assert(fread(frames, 1, bytes, raw) == bytes);
    assert(fgetc(raw) == EOF && !ferror(raw));
    assert(fclose(raw) == 0);
}

static void check_card(lv_display_t *display, const turntable_state_t *state,
                       turntable_page_t page, const char *reference_path) {
    static uint16_t reference[PROFILE_HEIGHT][SCREEN_W];
    assert(state->page == page && state->intro_ms == 0);
    const unsigned top = page == TURNTABLE_PAGE_PROFILE ? PROFILE_Y : CONTACT_Y;
    const unsigned height = page == TURNTABLE_PAGE_PROFILE ? PROFILE_HEIGHT : CONTACT_HEIGHT;
    read_reference(reference_path, reference, height * sizeof(reference[0]));
    turntable_ui_update(state, 86, true);
    lv_refr_now(display);
    for (unsigned y = 0; y < height; ++y) {
        const uint16_t *row = &s_screen[(top + y) * SCREEN_W];
        for (unsigned x = 0; x < SCREEN_W; ++x) {
            const uint16_t expected = bsp_display_pixel_outside_rounded_rect(x, top + y, SCREEN_W, SCREEN_H, RADIUS)
                                      ? 0 : reference[y][x];
            if (row[x] == expected) continue;
            fprintf(stderr, "Page %d pixel (%u,%u): expected %04x, got %04x\n",
                    (int)page, x, top + y, expected, row[x]);
            abort();
        }
    }
}

static void check_pixel(const turntable_state_t *state, unsigned x, unsigned y,
                        uint16_t actual, uint16_t expected) {
    if (actual == expected) return;
    fprintf(stderr, "Pixel (%u,%u), clip %d frame %u, origin %u, pulse %u, dissolve %u: "
                    "expected %04x, got %04x\n",
            x, y, (int)state->clip, state->frame, state->origin, state->pulse_frame,
            state->dissolve_ms, expected, actual);
    abort();
}

static void render_checked(lv_display_t *display, const turntable_state_t *state) {
    assert(state->page == TURNTABLE_PAGE_ROBOT);
    turntable_ui_update(state, 86, true);
    lv_refr_now(display);
    check_brand_mark(&poke_brand_header, 18, 8);
    const uint8_t dissolve = turntable_state_overlay_opacity(state);
    const uint8_t opacity = dissolve ? (uint8_t)(255 - dissolve) : turntable_state_pulse_opacity(state);
    const uint16_t *overlay = dissolve ? s_heart[0] : s_pulse[state->pulse_frame];
    const uint16_t *reference = state->clip == TURNTABLE_HEART ?
        s_heart[state->frame] : s_wave[dissolve ? state->origin : state->frame];
    const unsigned left = dissolve ? 0 : TURNTABLE_PULSE_X;
    const unsigned first_row = dissolve ? 0 : TURNTABLE_PULSE_Y;
    const unsigned width = dissolve ? TURNTABLE_FRAME_WIDTH : TURNTABLE_PULSE_WIDTH;
    const unsigned height = dissolve ? TURNTABLE_FRAME_HEIGHT : TURNTABLE_PULSE_HEIGHT;
    for (unsigned y = 0; y < TURNTABLE_FRAME_HEIGHT; ++y) {
        const uint16_t *row = &s_screen[(STAGE_Y + y) * SCREEN_W + STAGE_X];
        const uint16_t *base = reference + y * TURNTABLE_FRAME_WIDTH;
        if (opacity <= LV_OPA_MIN || y < first_row || y >= first_row + height) {
            if (memcmp(row, base, TURNTABLE_FRAME_WIDTH * sizeof(*row)) != 0) {
                for (unsigned x = 0; x < TURNTABLE_FRAME_WIDTH; ++x) check_pixel(state, x, y, row[x], base[x]);
            }
            continue;
        }
        const uint16_t *top = overlay + (y - first_row) * width;
        for (unsigned x = 0; x < TURNTABLE_FRAME_WIDTH; ++x) {
            uint16_t expected = base[x];
            if (x >= left && x < left + width) {
                expected = opacity >= LV_OPA_MAX ? top[x - left] : lv_color_16_16_mix(top[x - left], base[x], opacity);
            }
            check_pixel(state, x, y, row[x], expected);
        }
    }
}

// The button driver reports the release before classifying the gesture.
static void click(turntable_state_t *state, bsp_btn_t key, uint32_t down, uint32_t completed) {
    turntable_state_button(state, key, BSP_BTN_PRESS, down);
    turntable_state_button(state, key, BSP_BTN_RELEASE, down + (completed - down) / 2);
    turntable_state_button(state, key, BSP_BTN_CLICK, completed);
    turntable_state_button(state, key, BSP_BTN_END, completed);
}

static lv_area_t check_footer(const char *text) {
    lv_obj_t *screen = lv_screen_active();
    for (unsigned i = 0; i < lv_obj_get_child_count(screen); ++i) {
        lv_obj_t *label = lv_obj_get_child(screen, (int32_t)i);
        if (!lv_obj_check_type(label, &lv_label_class) || !lv_obj_is_visible(label)) continue;
        if (!strstr(lv_label_get_text(label), text)) continue;
        lv_area_t bounds;
        lv_obj_get_coords(label, &bounds);
        assert(bounds.x1 >= 0 && bounds.x2 < SCREEN_W && bounds.y1 >= PROFILE_Y + PROFILE_HEIGHT && bounds.y2 < SCREEN_H);
        check_labels_fit(screen);
        const uint16_t background = lv_color_to_u16(lv_obj_get_style_bg_color(screen, 0));
        for (int y = bounds.y1; y <= bounds.y2; ++y) {
            for (int x = bounds.x1; x <= bounds.x2; ++x) {
                if (bsp_display_pixel_outside_rounded_rect(x, y, SCREEN_W, SCREEN_H, RADIUS)) continue;
                if (s_screen[y * SCREEN_W + x] != background) return bounds;
            }
        }
    }
    fprintf(stderr, "Missing visible footer text '%s'\n", text);
    abort();
}

static void check_clean_footer(turntable_page_t page) {
    const uint16_t background = lv_color_to_u16(lv_obj_get_style_bg_color(lv_screen_active(), 0));
    const bool profile = page == TURNTABLE_PAGE_PROFILE;
    lv_area_t battery = {0};
    if (profile) battery = check_footer("86%");
    unsigned battery_pixels = 0;
    for (int y = PROFILE_Y + PROFILE_HEIGHT; y < SCREEN_H; ++y) {
        for (int x = 0; x < SCREEN_W; ++x) {
            const uint16_t expected = bsp_display_pixel_outside_rounded_rect(x, y, SCREEN_W, SCREEN_H, RADIUS)
                                      ? 0 : background;
            if (s_screen[y * SCREEN_W + x] == expected) continue;
            assert(profile && x >= battery.x1 && x <= battery.x2 && y >= battery.y1 && y <= battery.y2);
            ++battery_pixels;
        }
    }
    assert(!profile || battery_pixels > 0);
}

// A launch failure leaves the wearer on the same page and allows a retry.
static void check_game_launch(lv_display_t *display, turntable_state_t state) {
    const turntable_page_t page = state.page;
    check_clean_footer(page);
    const uint32_t now = state.last_tick_ms;
    turntable_state_button(&state, BSP_BTN_UP, BSP_BTN_PRESS, now);
    turntable_state_button(&state, BSP_BTN_UP, BSP_BTN_RELEASE, now + 50);
    turntable_state_button(&state, BSP_BTN_UP, BSP_BTN_PRESS, now + 100);
    turntable_state_button(&state, BSP_BTN_UP, BSP_BTN_RELEASE, now + 150);
    turntable_state_button(&state, BSP_BTN_UP, BSP_BTN_DOUBLE, now + 200);
    turntable_state_button(&state, BSP_BTN_UP, BSP_BTN_END, now + 200);
    assert(state.game_status == TURNTABLE_GAME_OPENING && state.page == page);
    turntable_ui_update(&state, 86, true);
    lv_refr_now(display);
    check_footer("Opening PokeWalk");
    state.game_status = TURNTABLE_GAME_UNAVAILABLE;
    turntable_ui_update(&state, 86, true);
    lv_refr_now(display);
    check_footer("PokeWalk unavailable");
    state.game_status = TURNTABLE_GAME_IDLE;
    turntable_ui_update(&state, 86, false);
    lv_refr_now(display);
    check_footer("Keys unavailable");
    turntable_ui_update(&state, 86, true);
    lv_refr_now(display);
    check_clean_footer(page);
}

static void capture_badge_navigation(lv_display_t *display, const char *directory) {
    turntable_state_t state;
    turntable_state_startup(&state, 0);
    turntable_ui_update(&state, 86, true);
    check_intro(display);
    write_ppm(directory, "ui-splash");
    turntable_state_tick(&state, TURNTABLE_INTRO_MS);
    assert(state.intro_ms == 0);
    turntable_ui_finish_intro();
    turntable_ui_finish_intro();
    check_card(display, &state, TURNTABLE_PAGE_PROFILE, PROFILE_REFERENCE_PATH);
    write_ppm(directory, "ui-profile");
    check_game_launch(display, state);

    uint32_t now = TURNTABLE_INTRO_MS + PROFILE_VIEW_MS;
    click(&state, BSP_BTN_OK, now - 100, now);
    check_card(display, &state, TURNTABLE_PAGE_CONTACT, CONTACT_REFERENCE_PATH);
    write_ppm(directory, "ui-contact");
    check_game_launch(display, state);
    now += CONTACT_VIEW_MS;
    click(&state, BSP_BTN_OK, now - 100, now);
    check_card(display, &state, TURNTABLE_PAGE_PROFILE, PROFILE_REFERENCE_PATH);
    now += PROFILE_RETURN_MS;
    click(&state, BSP_BTN_DOWN, now - 100, now);
    assert(state.action == TURNTABLE_ORBIT && state.frame == 0);
    render_checked(display, &state);
    check_game_launch(display, state);

    // Leave while the robot is holding its beating heart to catch stale layers.
    now += 100;
    click(&state, BSP_BTN_UP, now, now);
    now += (TURNTABLE_HEART_FRAME_COUNT - 1) * TURNTABLE_HEART_STEP_MS + 4 * TURNTABLE_PULSE_STEP_MS;
    turntable_state_tick(&state, now);
    assert(state.action == TURNTABLE_PERFORM_HEART && state.pulse_frame != 0);
    render_checked(display, &state);
    click(&state, BSP_BTN_OK, now, now + 100);
    check_card(display, &state, TURNTABLE_PAGE_PROFILE, PROFILE_REFERENCE_PATH);
    check_clean_footer(state.page);
}

static void check_clipped_redraw(lv_display_t *display) {
    turntable_state_t state;
    turntable_state_init(&state, 0);
    turntable_state_tick(&state, 1000);
    const turntable_tile_t *lower = turntable_assets_wave_tile(state.frame, 1);
    assert(state.frame != 0 && lower && lower->image.header.w > 21 && lower->image.header.h > 23);
    const int x = STAGE_X + lower->x + lower->image.header.w / 2;
    const int y = STAGE_Y + lower->y + 7;
    const lv_area_t clip = { .x1 = x - 9, .y1 = y, .x2 = x + 9, .y2 = y + 15 };
    // Force an interior rectangle of the lower band to redraw, first on its
    // own and then through the semi-transparent full-frame heart overlay.
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) {
            click(&state, BSP_BTN_UP, 1000, 1000);
            turntable_state_tick(&state, 1000 + TURNTABLE_DISSOLVE_MS / 2);
            const uint8_t opacity = turntable_state_overlay_opacity(&state);
            assert(opacity > LV_OPA_MIN && opacity < LV_OPA_MAX);
        }
        render_checked(display, &state);
        for (int row = clip.y1; row <= clip.y2; ++row) {
            for (int col = clip.x1; col <= clip.x2; ++col) s_screen[row * SCREEN_W + col] ^= 0xffff;
        }
        assert(lv_obj_invalidate_area(lv_screen_active(), &clip) == LV_RESULT_OK);
        render_checked(display, &state);
    }
}

// Trigger during the last second of the wave and capture its visible
// transitions on the GIF's 10 ms clock, including the uninterrupted pose hold.
static void capture_heart(lv_display_t *display, const char *directory, turntable_state_t *state) {
    char path[4096];
    int n = snprintf(path, sizeof(path), "%s/heart-timing.txt", directory);
    assert(n > 0 && (size_t)n < sizeof(path));
    FILE *timing = fopen(path, "w");
    assert(timing);
    turntable_state_init(state, 0);
    const uint32_t trigger = (TRIGGER_FRAME * 1000u + TURNTABLE_FPS - 1) / TURNTABLE_FPS;
    click(state, BSP_BTN_UP, trigger - 100, trigger);
    assert(state->frame == TRIGGER_FRAME);
    bool seen[TURNTABLE_HEART_FRAME_COUNT] = {false};
    bool pulse_seen[TURNTABLE_PULSE_FRAME_COUNT] = {false};
    bool blended = false;
    unsigned previous_time = 0;
    int previous = -1;
    int previous_opacity = -1;
    int previous_pulse = -1;
    char name[32] = "";
    for (unsigned t = 0; ; t += 10) {
        assert(t < 10000);
        turntable_state_tick(state, trigger + t);
        const int current = state->clip * TURNTABLE_FRAME_COUNT + state->frame;
        const int opacity = turntable_state_overlay_opacity(state);
        if (state->action != TURNTABLE_ORBIT) {
            if (current == previous && opacity == previous_opacity && state->pulse_frame == previous_pulse) continue;
            // GIF players can stretch 10 ms delays. Sample the blend at the
            // firmware app task's 20 ms cadence while retaining 50 ms poses.
            if (previous >= 0 && t - previous_time < 20) continue;
        }
        if (previous >= 0) fprintf(timing, "%s %u\n", name, t - previous_time);
        if (state->action == TURNTABLE_ORBIT) break;
        render_checked(display, state);
        snprintf(name, sizeof(name), "interaction-%04u", t);
        write_ppm(directory, name);
        if (state->clip == TURNTABLE_HEART) {
            if (state->frame == TURNTABLE_HEART_FRAME_COUNT - 1) {
                if (state->pulse_frame == 4) write_ppm(directory, "ui-heart");
                pulse_seen[state->pulse_frame] = true;
            }
            seen[state->frame] = true;
        }
        if (opacity > 32 && opacity < 220) blended = true;
        previous_opacity = opacity;
        previous_pulse = state->pulse_frame;
        previous = current;
        previous_time = t;
    }
    for (unsigned i = 0; i < TURNTABLE_HEART_FRAME_COUNT; ++i) assert(seen[i]);
    for (unsigned i = 0; i < TURNTABLE_PULSE_FRAME_COUNT; ++i) assert(pulse_seen[i]);
    assert(blended);
    assert(fclose(timing) == 0);
}

static void check_interrupted_beat(lv_display_t *display) {
    turntable_state_t s;
    turntable_state_init(&s, 0);
    click(&s, BSP_BTN_UP, 0, 0);
    const unsigned now = (TURNTABLE_HEART_FRAME_COUNT - 1) * TURNTABLE_HEART_STEP_MS +
                         4 * TURNTABLE_PULSE_STEP_MS;
    turntable_state_tick(&s, now);
    render_checked(display, &s);
    assert(s.pulse_frame == 4);
    click(&s, BSP_BTN_DOWN, now, now);
    assert(s.action == TURNTABLE_RECENTER);
    for (unsigned i = 0; i <= TURNTABLE_PULSE_RELEASE_MS; i += 20) {
        turntable_state_tick(&s, now + i);
        render_checked(display, &s);
    }
    assert(s.pulse_frame == 0);
    turntable_state_tick(&s, now + TURNTABLE_PULSE_RELEASE_MS +
                            (TURNTABLE_HEART_FRAME_COUNT - 1) * TURNTABLE_HEART_STEP_MS + 1000);
    assert(s.action == TURNTABLE_ORBIT && s.frame == TURNTABLE_FPS);
    render_checked(display, &s);
}

static void check_heart_entry_blend(lv_display_t *display) {
    turntable_state_t s;
    const unsigned from = 1000; // Start from a non-front wave tile pair.
    turntable_state_init(&s, 0);
    click(&s, BSP_BTN_UP, from - 100, from);
    // Verify both endpoints and small alpha values rounded away by RGB565.
    for (unsigned t = 0; t <= TURNTABLE_DISSOLVE_MS; ++t) {
        turntable_state_tick(&s, from + t);
        render_checked(display, &s);
    }
    assert(s.action == TURNTABLE_PERFORM_HEART && s.clip == TURNTABLE_HEART && s.frame == 0);
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "Usage: %s OUTPUT_DIRECTORY\n", argv[0]); return 2; }
    lv_init();
    assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 5);
    lv_display_t *display = lv_display_create(SCREEN_W, SCREEN_H);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, s_draw, NULL, sizeof(s_draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    assert(turntable_assets_valid());
    assert(turntable_assets_wave_tile(TURNTABLE_FRAME_COUNT, 0) == NULL);
    assert(turntable_assets_wave_tile(0, TURNTABLE_WAVE_BANDS) == NULL);
    assert(turntable_assets_heart(TURNTABLE_HEART_FRAME_COUNT) == NULL);
    assert(turntable_assets_pulse(TURNTABLE_PULSE_FRAME_COUNT) == NULL);
    read_reference(WAVE_REFERENCE_PATH, s_wave, sizeof(s_wave));
    read_reference(HEART_REFERENCE_PATH, s_heart, sizeof(s_heart));
    read_reference(PULSE_REFERENCE_PATH, s_pulse, sizeof(s_pulse));
    assert(memcmp(s_wave[0], s_heart[0], TURNTABLE_FRAME_BYTES) == 0);
    char path[4096];
    int n = snprintf(path, sizeof(path), "%s/wave-timing.txt", argv[1]);
    assert(n > 0 && (size_t)n < sizeof(path));
    FILE *timing = fopen(path, "w");
    assert(timing && fprintf(timing, "%u %u %u %u %u %u %u\n", (unsigned)TURNTABLE_FRAME_COUNT,
                             (unsigned)TURNTABLE_FPS, (unsigned)TRIGGER_FRAME, (unsigned)TURNTABLE_INTRO_MS,
                             (unsigned)PROFILE_VIEW_MS, (unsigned)CONTACT_VIEW_MS, (unsigned)PROFILE_RETURN_MS) > 0);
    assert(fclose(timing) == 0);
    lv_obj_t *initial_screen = lv_screen_active();
    assert(turntable_ui_create());
    capture_badge_navigation(display, argv[1]);
    turntable_state_t state;
    turntable_state_init(&state, 0);
    for (unsigned i = 0; i < TURNTABLE_FRAME_COUNT; ++i) {
        const uint32_t ms = (i * 1000u + TURNTABLE_FPS - 1) / TURNTABLE_FPS;
        turntable_state_tick(&state, ms);
        assert(state.frame == i);
        render_checked(display, &state);
        char name[32];
        snprintf(name, sizeof(name), "ui-%02u", i);
        write_ppm(argv[1], name);
    }
    capture_heart(display, argv[1], &state);
    check_interrupted_beat(display);
    check_heart_entry_blend(display);
    check_clipped_redraw(display);
    turntable_ui_update(&state, -1, false);
    lv_refr_now(display);
    write_ppm(argv[1], "ui-keys-unavailable");
    // Exercise recreation after leaving and deleting the application screen.
    lv_screen_load(initial_screen);
    turntable_ui_destroy();
    assert(turntable_ui_create());
    turntable_ui_update(&state, 100, true);
    check_intro(display);
    turntable_ui_finish_intro();
    turntable_ui_update(&state, 100, true);
    lv_refr_now(display);
    write_ppm(argv[1], "ui-recreated");
    render_checked(display, &state);
    lv_screen_load(initial_screen);
    turntable_ui_destroy();
    lv_deinit();
    printf("Poke Robotics LVGL preview: PASS (startup logo, profile, contact, navigation, clean footers and transient status, branded header, %u wave, %u heart, "
           "%u pulse frames, interruptions, screen recreation)\n",
           (unsigned)TURNTABLE_FRAME_COUNT, (unsigned)TURNTABLE_HEART_FRAME_COUNT,
           (unsigned)TURNTABLE_PULSE_FRAME_COUNT);
    return 0;
}
