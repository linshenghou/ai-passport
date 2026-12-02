#include "turntable_ui.h"
#include "turntable_assets.h"
#include "turntable_decoder.h"
#include "poke_brand_assets.h"

// The stage and the background of each RGB565 frame share color 0x0841.
#define STAGE       0x080A0D
#define BRAND_PINK  0xF7C9D7
#define SECONDARY   0xAAB1B8
#define HAIRLINE    0x44505A
#define AMBER       0xFFC272

enum { RULER_X = 18, RULER_WIDTH = 204, CURSOR_WIDTH = 3 };
enum { STAGE_X = (240 - TURNTABLE_FRAME_WIDTH) / 2, STAGE_Y = 42 };

static lv_obj_t *s_screen;
static lv_obj_t *s_intro;
static lv_obj_t *s_wordmark;
static lv_obj_t *s_header_line;
static lv_obj_t *s_robot;
static lv_obj_t *s_card;
static lv_obj_t *s_model[TURNTABLE_WAVE_BANDS];
static lv_obj_t *s_overlay;
static lv_obj_t *s_battery;
static lv_obj_t *s_angle;
static lv_obj_t *s_status;
static lv_obj_t *s_hint;
static lv_obj_t *s_cursor;
static int s_base_clip, s_base_frame;
static const lv_image_dsc_t *s_overlay_image;
static int s_page, s_azimuth, s_opacity, s_soc, s_buttons, s_action;
static int s_game_status;

static lv_obj_t *label(lv_obj_t *parent, int x, int y, int width, const char *text,
                       const lv_font_t *font, uint32_t color) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_width(obj, width);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, text);
    return obj;
}

static lv_obj_t *mark(lv_obj_t *parent, int x, int y, int width, int height, uint32_t color) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

static lv_obj_t *brand_mark(lv_obj_t *parent, const lv_image_dsc_t *mask) {
    lv_obj_t *image = lv_image_create(parent);
    lv_image_set_src(image, mask);
    lv_obj_set_style_image_recolor(image, lv_color_hex(BRAND_PINK), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    return image;
}

// During a crossfade the cropped wave is the bottom layer. The complete
// front view covers the entire stage, including the gaps around both bands.
static void show_base(turntable_clip_t clip, unsigned frame) {
    if (s_base_clip == (int)clip && s_base_frame == (int)frame) return;
    if (clip == TURNTABLE_WAVE) {
        for (unsigned i = 0; i < TURNTABLE_WAVE_BANDS; ++i) {
            const turntable_tile_t *tile = turntable_assets_wave_tile(frame, i);
            lv_obj_set_pos(s_model[i], STAGE_X + tile->x, STAGE_Y + tile->y);
            lv_image_set_src(s_model[i], &tile->image);
            lv_obj_remove_flag(s_model[i], LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        lv_obj_set_pos(s_model[0], STAGE_X, STAGE_Y);
        lv_image_set_src(s_model[0], turntable_assets_heart(frame));
        lv_obj_add_flag(s_model[1], LV_OBJ_FLAG_HIDDEN);
    }
    s_base_clip = (int)clip;
    s_base_frame = (int)frame;
}

bool turntable_ui_create(void) {
    if (s_screen) return true;
    if (!turntable_assets_valid() || !turntable_decoder_register()) return false;
    s_screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_screen);
    lv_obj_remove_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(s_screen, 240, 320);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(STAGE), 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);

    s_wordmark = brand_mark(s_screen, &poke_brand_header);
    lv_obj_set_pos(s_wordmark, 18, 8);
    s_battery = label(s_screen, 195, 16, 27, "--%", &lv_font_montserrat_10, SECONDARY);
    lv_obj_set_style_text_align(s_battery, LV_TEXT_ALIGN_RIGHT, 0);
    s_header_line = mark(s_screen, 18, 38, 204, 1, HAIRLINE);

    s_robot = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_robot);
    lv_obj_remove_flag(s_robot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s_robot, 240, 320);
    for (unsigned i = 0; i < TURNTABLE_WAVE_BANDS; ++i) s_model[i] = lv_image_create(s_robot);
    s_base_clip = s_base_frame = -1;
    show_base(TURNTABLE_WAVE, 0);

    // Camera dissolves and the local heartbeat occupy different playback phases.
    s_overlay = lv_image_create(s_robot);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    // Quarter-turn graduations and a moving cursor mark the current azimuth.
    mark(s_robot, RULER_X, 261, RULER_WIDTH, 1, HAIRLINE);
    for (unsigned i = 0; i <= 4; ++i) {
        mark(s_robot, RULER_X + (RULER_WIDTH - 1) * i / 4, 261, 1, 4, HAIRLINE);
    }
    s_cursor = mark(s_robot, RULER_X, 258, CURSOR_WIDTH, 8, AMBER);
    s_angle = label(s_robot, 18, 268, 130, "", &lv_font_montserrat_20, BRAND_PINK);
    s_status = label(s_robot, 144, 274, 78, "", &lv_font_montserrat_10, BRAND_PINK);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_RIGHT, 0);
    s_card = lv_image_create(s_screen);
    lv_obj_set_pos(s_card, 0, 46);
    s_hint = label(s_screen, 18, 291, 204, "", &lv_font_montserrat_10, SECONDARY);

    s_intro = mark(s_screen, 0, 0, 240, 320, STAGE);
    lv_obj_center(brand_mark(s_intro, &poke_brand_splash));

    s_overlay_image = NULL;
    s_page = s_azimuth = s_buttons = s_action = s_game_status = -1;
    s_opacity = 0;
    s_soc = -2;
    lv_screen_load(s_screen);
    return true;
}

void turntable_ui_finish_intro(void) {
    if (s_intro) {
        lv_obj_delete(s_intro);
        s_intro = NULL;
    }
}

void turntable_ui_update(const turntable_state_t *state, int battery_percent, bool buttons_ready) {
    if (!s_screen) return;
    if (battery_percent != s_soc) {
        s_soc = battery_percent;
        if (battery_percent < 0 || battery_percent > 100) lv_label_set_text(s_battery, "--%");
        else lv_label_set_text_fmt(s_battery, "%d%%", battery_percent);
    }
    if (s_page != (int)state->page) {
        s_page = (int)state->page;
        const bool profile = state->page == TURNTABLE_PAGE_PROFILE;
        lv_obj_set_width(s_hint, profile ? 174 : 204);
        lv_obj_set_flag(s_wordmark, LV_OBJ_FLAG_HIDDEN, profile);
        lv_obj_set_flag(s_header_line, LV_OBJ_FLAG_HIDDEN, profile);
        lv_obj_set_y(s_battery, profile ? 299 : 16);
        if (state->page == TURNTABLE_PAGE_ROBOT) {
            lv_obj_add_flag(s_card, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_robot, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_robot, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_y(s_card, profile ? 6 : 46);
            lv_image_set_src(s_card, profile ? &poke_profile_image : &poke_contact_image);
            lv_obj_remove_flag(s_card, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (s_buttons != buttons_ready || s_game_status != (int)state->game_status) {
        s_buttons = buttons_ready;
        s_game_status = state->game_status;
        const char *hint = NULL;
        if (state->game_status == TURNTABLE_GAME_OPENING) hint = "Opening PokeWalk...";
        else if (!buttons_ready) hint = "Keys unavailable";
        else if (state->game_status == TURNTABLE_GAME_UNAVAILABLE) hint = "PokeWalk unavailable\nDouble Up to retry";
        if (hint) lv_label_set_text_static(s_hint, hint);
        lv_obj_set_flag(s_hint, LV_OBJ_FLAG_HIDDEN, hint == NULL);
    }
    if (state->page != TURNTABLE_PAGE_ROBOT) return;
    const uint8_t dissolve = turntable_state_overlay_opacity(state);
    show_base(state->clip, dissolve ? state->origin : state->frame);
    const uint8_t opacity = dissolve ? (uint8_t)(255 - dissolve) : turntable_state_pulse_opacity(state);
    if (opacity) {
        const lv_image_dsc_t *overlay = dissolve ? turntable_assets_heart(0) : turntable_assets_pulse(state->pulse_frame);
        if (overlay != s_overlay_image) {
            s_overlay_image = overlay;
            lv_obj_set_pos(s_overlay, STAGE_X + (dissolve ? 0 : TURNTABLE_PULSE_X),
                           STAGE_Y + (dissolve ? 0 : TURNTABLE_PULSE_Y));
            lv_image_set_src(s_overlay, overlay);
        }
    }
    if (s_opacity != opacity) {
        if (opacity) {
            lv_obj_set_style_image_opa(s_overlay, opacity, 0);
            lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
        }
        s_opacity = opacity;
    }
    // During a camera dissolve the readout follows the dominant source image.
    const unsigned azimuth = dissolve >= 128 ? turntable_assets_azimuth(TURNTABLE_WAVE, state->origin) :
                                              turntable_assets_azimuth(state->clip, state->frame);
    if (s_azimuth != (int)azimuth) {
        s_azimuth = (int)azimuth;
        lv_label_set_text_fmt(s_angle, "%03u°", azimuth);
        lv_obj_set_x(s_cursor, RULER_X + (RULER_WIDTH - CURSOR_WIDTH) * (int)azimuth / 360);
    }
    if (s_action != (int)state->action) {
        s_action = state->action;
        const char *status = "WAVING";
        if (state->action == TURNTABLE_RECENTER) status = "RETURNING";
        else if (state->action == TURNTABLE_PERFORM_HEART) status = "HEART";
        lv_label_set_text(s_status, status);
    }
}

void turntable_ui_destroy(void) {
    if (!s_screen) return;
    lv_obj_delete(s_screen);
    s_screen = NULL;
    s_intro = NULL;
}
