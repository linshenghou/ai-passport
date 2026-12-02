#include "taku_state.h"

void taku_state_init(taku_state_t *state, uint32_t now_ms) {
    *state = (taku_state_t){
        .last_tick_ms = now_ms,
        .last_input_ms = now_ms,
        .playing = true,
    };
}

void taku_state_tick(taku_state_t *state, uint32_t now_ms) {
    // Unsigned subtraction survives the 32-bit millisecond clock wrapping.
    // Advance to the elapsed-time frame in one operation after a delayed redraw.
    const uint32_t elapsed = now_ms - state->last_tick_ms;
    state->last_tick_ms = now_ms;
    if (!state->playing) return;
    const uint64_t phase = (uint64_t)elapsed * TAKU_FPS + state->phase;
    state->frame = (uint8_t)((state->frame + phase / 1000) % TAKU_FRAME_COUNT);
    state->phase = (uint16_t)(phase % 1000);
}

unsigned taku_state_view(const taku_state_t *state) {
    // Both side elevations share the SIDE tab during the continuous turn.
    if (state->frame < 9 || state->frame >= 63) return 0;
    if (state->frame >= 27 && state->frame < 45) return 2;
    return 1;
}

unsigned taku_state_backlight(const taku_state_t *state, uint32_t now_ms) {
    if (state->playing) return 75;
    const uint32_t idle_ms = now_ms - state->last_input_ms;
    if (idle_ms >= TAKU_OFF_AFTER_MS) return 0;
    if (idle_ms >= TAKU_DIM_AFTER_MS) return 15;
    return 75;
}

void taku_state_input(taku_state_t *state, taku_input_t input, uint32_t now_ms) {
    if (input < TAKU_INPUT_PRESS || input > TAKU_INPUT_RESET) return;
    taku_state_tick(state, now_ms);
    const bool dimmed = taku_state_backlight(state, now_ms) != 75;
    state->last_input_ms = now_ms;
    if (input == TAKU_INPUT_PRESS) {
        // The button driver emits PRESS before CLICK/DOUBLE/LONG. Waking must
        // not also change the paused view or unexpectedly start the animation.
        if (dimmed) state->wake_only = true;
        return;
    }
    if (state->wake_only || dimmed) {
        state->wake_only = false;
        return;
    }
    if (input == TAKU_INPUT_NOOP) return;
    if (input == TAKU_INPUT_RESET) {
        state->frame = 0;
        state->phase = 0;
        state->playing = true;
    } else if (input == TAKU_INPUT_TOGGLE) {
        state->playing = !state->playing;
        state->phase = 0;
    } else {
        static const uint8_t views[] = { 0, 18, 36 };
        const unsigned view = taku_state_view(state);
        unsigned step = (input == TAKU_INPUT_NEXT || input == TAKU_INPUT_PREVIOUS_DOUBLE) ? 1 : 2;
        state->frame = views[(view + step) % 3];
        state->playing = false;
        state->phase = 0;
    }
}
