// Pure turntable timing and controls; no ESP-IDF or LVGL dependency.
#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    TAKU_FRAME_COUNT = 72,
    TAKU_FRAME_WIDTH = 160,
    TAKU_FRAME_HEIGHT = 216,
    TAKU_FRAME_BYTES = TAKU_FRAME_WIDTH * TAKU_FRAME_HEIGHT * 2,
    TAKU_FPS = 12,
    TAKU_DIM_AFTER_MS = 30000,
    TAKU_OFF_AFTER_MS = 120000,
};

typedef enum {
    TAKU_INPUT_PRESS,
    TAKU_INPUT_NOOP, // Long holds on non-OK keys still finish a wake gesture.
    TAKU_INPUT_PREVIOUS,
    TAKU_INPUT_NEXT,
    TAKU_INPUT_PREVIOUS_DOUBLE,
    TAKU_INPUT_NEXT_DOUBLE,
    TAKU_INPUT_TOGGLE,
    TAKU_INPUT_RESET,
} taku_input_t;

typedef struct {
    uint32_t last_tick_ms;
    uint32_t last_input_ms;
    uint16_t phase; // Fractional frame, in 1/1000 frame units.
    uint8_t frame;
    bool playing;
    bool wake_only; // Consume the action belonging to a wake-up press.
} taku_state_t;

void taku_state_init(taku_state_t *state, uint32_t now_ms);
void taku_state_tick(taku_state_t *state, uint32_t now_ms);
void taku_state_input(taku_state_t *state, taku_input_t input, uint32_t now_ms);
unsigned taku_state_view(const taku_state_t *state); // FRONT=0, SIDE=1, REAR=2.
unsigned taku_state_backlight(const taku_state_t *state, uint32_t now_ms);
