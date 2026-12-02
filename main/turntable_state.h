// Animation timing and controls shared by the firmware and the desktop preview.
#pragma once

#include "bsp_button_events.h"
#include <stdbool.h>
#include <stdint.h>

enum {
    TURNTABLE_FRAME_COUNT = 144,
    TURNTABLE_HEART_FRAME_COUNT = 30,
    TURNTABLE_PULSE_FRAME_COUNT = 22,
    TURNTABLE_PULSE_X = 40,
    TURNTABLE_PULSE_Y = 84,
    TURNTABLE_PULSE_WIDTH = 80,
    TURNTABLE_PULSE_HEIGHT = 80,
    TURNTABLE_FRAME_WIDTH = 160,
    TURNTABLE_FRAME_HEIGHT = 216,
    TURNTABLE_FRAME_BYTES = TURNTABLE_FRAME_WIDTH * TURNTABLE_FRAME_HEIGHT * 2,
    TURNTABLE_FPS = 12,
    TURNTABLE_INTRO_MS = 1200,
    TURNTABLE_NEAR_FRONT_FRAMES = 3,
    TURNTABLE_TURN_STEP_MS = 65,
    TURNTABLE_DISSOLVE_MS = 240,
    TURNTABLE_HEART_STEP_MS = 50,
    TURNTABLE_PULSE_STEP_MS = 50,
    TURNTABLE_HEART_HOLD_MS = TURNTABLE_PULSE_FRAME_COUNT * TURNTABLE_PULSE_STEP_MS,
    TURNTABLE_PULSE_RELEASE_MS = 120,
    TURNTABLE_DIM_AFTER_MS = 30000,
    TURNTABLE_OFF_AFTER_MS = 120000,
};

typedef enum {
    TURNTABLE_PAGE_PROFILE,
    TURNTABLE_PAGE_CONTACT,
    TURNTABLE_PAGE_ROBOT,
} turntable_page_t;

typedef enum {
    TURNTABLE_GAME_IDLE,
    TURNTABLE_GAME_OPENING,
    TURNTABLE_GAME_UNAVAILABLE,
} turntable_game_status_t;

typedef enum {
    TURNTABLE_WAVE,
    TURNTABLE_HEART,
} turntable_clip_t;

typedef enum {
    TURNTABLE_ORBIT,
    TURNTABLE_PERFORM_HEART,
    TURNTABLE_RECENTER,
} turntable_action_t;

typedef struct {
    uint32_t last_tick_ms;
    uint32_t last_input_ms;
    uint32_t gesture_ms;
    uint16_t intro_ms; // Remaining time on the startup logo.
    uint16_t dissolve_ms; // Time remaining toward the shared front pose.
    uint16_t phase; // Fractional wave frame in thousandths.
    uint8_t frame;  // Index within the displayed clip.
    uint8_t pulse_frame; // Local heartbeat patch on the held heart pose; zero matches the base image.
    uint8_t origin; // Frame at the start of the current action.
    turntable_page_t page;
    turntable_game_status_t game_status;
    turntable_clip_t clip;
    turntable_action_t action;
    uint8_t wake_buttons; // Keys whose current gesture only restores brightness.
    uint8_t up_presses;   // Consecutive UP presses in the pending driver gesture.
} turntable_state_t;

void turntable_state_init(turntable_state_t *state, uint32_t now_ms);
void turntable_state_startup(turntable_state_t *state, uint32_t now_ms);
bool turntable_state_animating(const turntable_state_t *state);
void turntable_state_tick(turntable_state_t *state, uint32_t now_ms);
void turntable_state_button(turntable_state_t *state, bsp_btn_t key, bsp_btn_ev_t event, uint32_t now_ms);
uint8_t turntable_state_overlay_opacity(const turntable_state_t *state);
uint8_t turntable_state_pulse_opacity(const turntable_state_t *state);
unsigned turntable_state_backlight(const turntable_state_t *state, uint32_t now_ms);
