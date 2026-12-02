#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "taku_state.h"

static void assert_frame(const taku_state_t *state, unsigned frame, bool playing) {
    assert(state->frame == frame);
    assert(state->playing == playing);
    assert(state->phase < 1000);
}

int main(void) {
    taku_state_t state;
    taku_state_init(&state, 100);
    assert_frame(&state, 0, true);
    taku_state_tick(&state, 183);
    assert_frame(&state, 0, true);
    taku_state_tick(&state, 184);
    assert_frame(&state, 1, true);
    taku_state_tick(&state, 6100);
    assert_frame(&state, 0, true); // Exact 6 second revolution; no rounding drift.
    taku_state_tick(&state, 6100 + 6000 * 11 + 1500);
    assert_frame(&state, 18, true); // A delayed task skips directly to current pose.
    assert(taku_state_view(&state) == 1);

    taku_state_input(&state, TAKU_INPUT_TOGGLE, 73600);
    const unsigned paused = state.frame;
    taku_state_tick(&state, 94600);
    assert_frame(&state, paused, false);
    taku_state_input(&state, TAKU_INPUT_TOGGLE, 94600);
    taku_state_tick(&state, 95600);
    assert_frame(&state, (paused + 12) % TAKU_FRAME_COUNT, true);

    taku_state_input(&state, TAKU_INPUT_RESET, 95600);
    assert_frame(&state, 0, true);
    taku_state_input(&state, TAKU_INPUT_PREVIOUS, 95600);
    assert_frame(&state, 36, false);
    taku_state_input(&state, TAKU_INPUT_NEXT, 95600);
    assert_frame(&state, 0, false);
    taku_state_input(&state, TAKU_INPUT_NEXT_DOUBLE, 95600);
    assert_frame(&state, 36, false);
    taku_state_input(&state, TAKU_INPUT_PREVIOUS_DOUBLE, 95600);
    assert_frame(&state, 0, false);
    taku_state_input(&state, TAKU_INPUT_NEXT, 95600);
    assert_frame(&state, 18, false);
    assert(taku_state_backlight(&state, 125599) == 75);
    assert(taku_state_backlight(&state, 125600) == 15);
    assert(taku_state_backlight(&state, 215600) == 0);
    taku_state_input(&state, TAKU_INPUT_PRESS, 215601);
    assert(taku_state_backlight(&state, 215601) == 75);
    taku_state_input(&state, TAKU_INPUT_TOGGLE, 215800);
    assert_frame(&state, 18, false); // Wake action consumes the whole gesture.
    taku_state_input(&state, TAKU_INPUT_PRESS, 215900);
    taku_state_input(&state, TAKU_INPUT_TOGGLE, 216100);
    assert_frame(&state, 18, true);
    assert(taku_state_backlight(&state, 400000) == 75);

    taku_state_init(&state, 0);
    taku_state_input(&state, TAKU_INPUT_TOGGLE, 0);
    taku_state_input(&state, TAKU_INPUT_PRESS, TAKU_OFF_AFTER_MS);
    taku_state_input(&state, TAKU_INPUT_NOOP, TAKU_OFF_AFTER_MS + 600);
    taku_state_input(&state, TAKU_INPUT_TOGGLE, TAKU_OFF_AFTER_MS + 1000);
    assert_frame(&state, 0, true); // Long non-OK hold also completes wake gesture.
    taku_state_input(&state, (taku_input_t)999, TAKU_OFF_AFTER_MS + 1000);
    assert_frame(&state, 0, true);

    taku_state_init(&state, UINT32_MAX - 500);
    taku_state_tick(&state, 499);
    assert_frame(&state, 12, true);
    taku_state_input(&state, TAKU_INPUT_TOGGLE, UINT32_MAX - 1000);
    assert(taku_state_backlight(&state, 28999) == 15);
    assert(taku_state_backlight(&state, 118999) == 0);

    // Every valid frame maps to exactly one visible tab, including the seam.
    for (unsigned frame = 0; frame < TAKU_FRAME_COUNT; ++frame) {
        state.frame = (uint8_t)frame;
        assert(taku_state_view(&state) <= 2);
    }
    state.frame = 54;
    assert(taku_state_view(&state) == 1);
    puts("Taku timing, navigation, clock wrap, and idle-wake tests: PASS");
    return 0;
}
