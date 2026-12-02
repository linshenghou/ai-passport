#include "taku_ui.h"
#include "taku_assets.h"

// Quantizes to the same RGB565 background (0x0841) as the rendered frames.
#define INK_BG 0x080A0D
#define INK_ACCENT 0xADD8F0
#define INK_LIGHT 0xEDF5FA
#define INK_MUTED 0x8EACBF
#define INK_LINE 0x38566C
#define PANEL_BG 0x0F1B27
#define PANEL_INK 0xEDF5FA
#define PANEL_MUTED 0xA3C3D7
#define TAB_ACTIVE 0x213C50
#define TAB_IDLE 0x101C28
#define TAB_EDGE 0x36556D

static lv_obj_t *s_screen;
static lv_obj_t *s_robot;
static lv_obj_t *s_angle;
static lv_obj_t *s_status;
static lv_obj_t *s_battery;
static lv_obj_t *s_tabs[3];
static lv_obj_t *s_tab_labels[3];
static int s_frame = -1, s_view = -1, s_soc = -2, s_running = -1, s_buttons = -1;

static lv_obj_t *label(int x, int y, int width, const char *text,
                       const lv_font_t *font, uint32_t color) {
    lv_obj_t *obj = lv_label_create(s_screen);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_width(obj, width);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_letter_space(obj, 0, 0);
    lv_label_set_text(obj, text);
    return obj;
}

static lv_obj_t *box(int x, int y, int width, int height, uint32_t color) {
    lv_obj_t *obj = lv_obj_create(s_screen);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

static void rule(int x, int y, int width, uint32_t color) {
    (void)box(x, y, width, 1, color);
}

bool taku_ui_create(void) {
    if (s_screen) return true;
    if (!taku_assets_valid()) return false;
    s_screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_screen);
    lv_obj_remove_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(s_screen, 240, 320);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(INK_BG), 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);

    // Midnight framing and pale text keep the white model on a dark stage.
    box(0, 0, 240, 31, PANEL_BG);
    label(20, 9, 49, "DYNA", &lv_font_montserrat_14, PANEL_INK);
    label(73, 12, 73, "ROBOTICS", &lv_font_montserrat_10, PANEL_MUTED);
    s_battery = label(174, 11, 45, "--%", &lv_font_montserrat_10, PANEL_INK);
    lv_obj_set_style_text_align(s_battery, LV_TEXT_ALIGN_RIGHT, 0);
    rule(12, 30, 216, PANEL_MUTED);
    label(12, 38, 76, "TAKU", &lv_font_montserrat_20, INK_LIGHT);
    label(132, 40, 96, "UNIT PROFILE", &lv_font_montserrat_10, INK_ACCENT);
    label(132, 52, 96, "PHYSICAL AGENT", &lv_font_montserrat_10, INK_MUTED);

    s_robot = lv_image_create(s_screen);
    lv_image_set_src(s_robot, taku_assets_frame(0));
    lv_obj_set_pos(s_robot, 40, 62);

    // Small engineering crop marks frame the model without a full-screen layer.
    rule(10, 70, 8, INK_LINE);
    box(10, 70, 1, 8, INK_LINE);
    rule(222, 70, 8, INK_LINE);
    box(229, 70, 1, 8, INK_LINE);
    rule(10, 267, 8, INK_LINE);
    box(10, 260, 1, 8, INK_LINE);
    rule(222, 267, 8, INK_LINE);
    box(229, 260, 1, 8, INK_LINE);

    // Dyna-2.1, section 2.2: Taku's whole-body controller runs at 100 Hz;
    // Dyna-2 is its world-action model. This is not the Passport display rate.
    // Source: https://www.dyna.co/dyna-2.1
    label(14, 87, 56, "CONTROL", &lv_font_montserrat_10, INK_MUTED);
    label(14, 101, 56, "100 Hz", &lv_font_montserrat_14, INK_LIGHT);
    rule(14, 133, 32, INK_LINE);
    box(45, 132, 3, 3, INK_ACCENT);

    label(180, 180, 50, "MODEL", &lv_font_montserrat_10, INK_MUTED);
    label(172, 194, 58, "DYNA-2", &lv_font_montserrat_14, INK_LIGHT);
    rule(202, 213, 25, INK_LINE);
    box(201, 212, 3, 3, INK_ACCENT);

    rule(12, 276, 216, INK_ACCENT);
    box(0, 278, 240, 42, PANEL_BG);
    s_status = label(14, 280, 138, "AUTO ROTATE", &lv_font_montserrat_10, PANEL_MUTED);
    s_angle = label(169, 280, 57, "000 DEG", &lv_font_montserrat_10, PANEL_INK);
    lv_obj_set_style_text_align(s_angle, LV_TEXT_ALIGN_RIGHT, 0);

    static const char *names[] = { "FRONT", "SIDE", "REAR" };
    for (unsigned i = 0; i < 3; ++i) {
        s_tabs[i] = box(14 + (int)i * 72, 296, 68, 19, TAB_IDLE);
        lv_obj_set_style_border_color(s_tabs[i], lv_color_hex(TAB_EDGE), 0);
        lv_obj_set_style_border_width(s_tabs[i], 1, 0);
        s_tab_labels[i] = lv_label_create(s_tabs[i]);
        lv_obj_set_style_text_font(s_tab_labels[i], &lv_font_montserrat_10, 0);
        lv_label_set_text(s_tab_labels[i], names[i]);
        lv_obj_center(s_tab_labels[i]);
    }
    s_frame = s_view = s_running = s_buttons = -1;
    s_soc = -2;
    lv_screen_load(s_screen);
    return true;
}

void taku_ui_update(const taku_state_t *state, int battery_percent, bool buttons_ready) {
    if (!s_screen) return;
    if (s_frame != state->frame) {
        s_frame = state->frame;
        lv_image_set_src(s_robot, taku_assets_frame(state->frame));
        lv_label_set_text_fmt(s_angle, "%03u DEG", (unsigned)state->frame * 5);
    }
    const int view = (int)taku_state_view(state);
    if (s_view != view) {
        s_view = view;
        for (int i = 0; i < 3; ++i) {
            const bool selected = i == view;
            lv_obj_set_style_bg_color(s_tabs[i], lv_color_hex(selected ? TAB_ACTIVE : TAB_IDLE), 0);
            lv_obj_set_style_border_color(s_tabs[i], lv_color_hex(selected ? INK_ACCENT : TAB_EDGE), 0);
            lv_obj_set_style_text_color(s_tab_labels[i], lv_color_hex(selected ? INK_ACCENT : PANEL_MUTED), 0);
        }
    }
    if (battery_percent != s_soc) {
        s_soc = battery_percent;
        if (battery_percent < 0 || battery_percent > 100) lv_label_set_text(s_battery, "--%");
        else lv_label_set_text_fmt(s_battery, "%d%%", battery_percent);
    }
    if (s_running != state->playing || s_buttons != buttons_ready) {
        s_running = state->playing;
        s_buttons = buttons_ready;
        lv_label_set_text(s_status, !buttons_ready ? "AUTO / KEYS OFF" :
                                   state->playing ? "AUTO ROTATE" : "PAUSED / OK:PLAY");
    }
}

void taku_ui_destroy(void) {
    // No UI-owned timer, callback, or worker exists; caller must stop updates.
    if (!s_screen) return;
    lv_obj_delete(s_screen);
    s_screen = s_robot = s_angle = s_status = s_battery = NULL;
    for (unsigned i = 0; i < 3; ++i) s_tabs[i] = s_tab_labels[i] = NULL;
}

lv_obj_t *taku_ui_screen(void) {
    return s_screen;
}
