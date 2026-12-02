#include "turntable_state.h"

void turntable_state_init(turntable_state_t *state, uint32_t now_ms) {
    *state = (turntable_state_t){
        .last_tick_ms = now_ms,
        .last_input_ms = now_ms,
        .page = TURNTABLE_PAGE_ROBOT,
    };
}

void turntable_state_startup(turntable_state_t *state, uint32_t now_ms) {
    turntable_state_init(state, now_ms);
    state->page = TURNTABLE_PAGE_PROFILE;
    state->intro_ms = TURNTABLE_INTRO_MS;
}

bool turntable_state_animating(const turntable_state_t *state) {
    return state->page == TURNTABLE_PAGE_ROBOT;
}

static void advance_wave(turntable_state_t *state, uint64_t elapsed_ms) {
    const uint64_t phase = elapsed_ms * TURNTABLE_FPS + state->phase;
    state->frame = (uint8_t)((state->frame + phase / 1000) % TURNTABLE_FRAME_COUNT);
    state->phase = (uint16_t)(phase % 1000);
}

// Signed frame distance to the shared front-facing greeting at index zero.
static int front_offset(unsigned frame) {
    return frame < TURNTABLE_FRAME_COUNT / 2 ? (int)frame : (int)frame - TURNTABLE_FRAME_COUNT;
}

static unsigned turn_duration(int offset) {
    const unsigned steps = (unsigned)(offset < 0 ? -offset : offset);
    return steps <= TURNTABLE_NEAR_FRONT_FRAMES ? steps * TURNTABLE_TURN_STEP_MS : TURNTABLE_DISSOLVE_MS;
}

// Use the adjacent opening or closing frames near the shared pose. From
// elsewhere in the orbit, blend the two Flash images for a short camera cut.
static void orbit_to_front(turntable_state_t *state, unsigned elapsed_ms) {
    const int offset = front_offset(state->origin);
    const unsigned duration = turn_duration(offset);
    state->clip = TURNTABLE_WAVE;
    state->dissolve_ms = 0;
    if (elapsed_ms >= duration) {
        state->frame = 0;
    } else if (offset < -TURNTABLE_NEAR_FRONT_FRAMES || offset > TURNTABLE_NEAR_FRONT_FRAMES) {
        state->frame = elapsed_ms ? 0 : state->origin;
        if (elapsed_ms) state->dissolve_ms = (uint16_t)(duration - elapsed_ms);
    } else {
        const int steps = (int)(elapsed_ms / TURNTABLE_TURN_STEP_MS);
        state->frame = (uint8_t)((state->origin + (offset < 0 ? steps : -steps) +
                                  TURNTABLE_FRAME_COUNT) % TURNTABLE_FRAME_COUNT);
    }
}

uint8_t turntable_state_overlay_opacity(const turntable_state_t *state) {
    // Smoothstep in fixed point gives the orbit pose's share of the blend.
    const uint32_t u = state->dissolve_ms * 255u / TURNTABLE_DISSOLVE_MS;
    return (uint8_t)((u * u * (3 * 255 - 2 * u) + (255u * 255u / 2)) / (255u * 255u));
}

uint8_t turntable_state_pulse_opacity(const turntable_state_t *state) {
    if (!state->pulse_frame) return 0;
    if (state->action != TURNTABLE_RECENTER) return 255;
    return (uint8_t)(255u * (TURNTABLE_PULSE_RELEASE_MS - state->gesture_ms) / TURNTABLE_PULSE_RELEASE_MS);
}

static void advance_recenter(turntable_state_t *state, uint32_t elapsed_ms) {
    uint64_t time = (uint64_t)state->gesture_ms + elapsed_ms;
    // A switch back to the wave can land on the strongest beat. Let its current image
    // settle into the matching hold pose before moving the hands apart.
    if (state->pulse_frame) {
        if (time < TURNTABLE_PULSE_RELEASE_MS) {
            state->gesture_ms = (uint32_t)time;
            return;
        }
        state->pulse_frame = 0;
        time -= TURNTABLE_PULSE_RELEASE_MS;
    }
    const unsigned end = state->clip == TURNTABLE_HEART ? state->origin * TURNTABLE_HEART_STEP_MS :
                         turn_duration(front_offset(state->origin));
    if (time >= end) {
        state->action = TURNTABLE_ORBIT;
        state->clip = TURNTABLE_WAVE;
        state->frame = 0;
        state->dissolve_ms = 0;
        advance_wave(state, time - end);
        return;
    }
    state->gesture_ms = (uint32_t)time;
    if (state->clip == TURNTABLE_HEART) {
        state->frame = (uint8_t)(state->origin - time / TURNTABLE_HEART_STEP_MS);
    } else {
        orbit_to_front(state, (unsigned)time);
    }
}

static void advance_gesture(turntable_state_t *state, uint32_t elapsed_ms) {
    const unsigned turn_ms = turn_duration(front_offset(state->origin));
    const unsigned raise_ms = (TURNTABLE_HEART_FRAME_COUNT - 1) * TURNTABLE_HEART_STEP_MS;
    const unsigned hold_end = raise_ms + TURNTABLE_HEART_HOLD_MS;
    const unsigned end = turn_ms + hold_end + raise_ms;
    const uint64_t time = (uint64_t)state->gesture_ms + elapsed_ms;
    state->pulse_frame = 0;

    if (time >= end) {
        state->action = TURNTABLE_ORBIT;
        state->clip = TURNTABLE_WAVE;
        state->frame = 0;
        state->dissolve_ms = 0;
        advance_wave(state, time - end);
        return;
    }

    state->gesture_ms = (uint32_t)time;
    if (time < turn_ms) {
        orbit_to_front(state, (unsigned)time);
    } else {
        const unsigned hand_time = (unsigned)time - turn_ms;
        unsigned frame = TURNTABLE_HEART_FRAME_COUNT - 1;
        if (hand_time < raise_ms) frame = hand_time / TURNTABLE_HEART_STEP_MS;
        else if (hand_time < hold_end) state->pulse_frame = (uint8_t)((hand_time - raise_ms) / TURNTABLE_PULSE_STEP_MS);
        else frame -= (hand_time - hold_end) / TURNTABLE_HEART_STEP_MS;
        state->frame = (uint8_t)frame;
        state->clip = TURNTABLE_HEART;
        state->dissolve_ms = 0;
    }
}

void turntable_state_tick(turntable_state_t *state, uint32_t now_ms) {
    // Unsigned subtraction also works when the millisecond clock wraps.
    uint32_t elapsed = now_ms - state->last_tick_ms;
    state->last_tick_ms = now_ms;
    if (state->intro_ms) {
        const unsigned held = elapsed < state->intro_ms ? elapsed : state->intro_ms;
        state->intro_ms -= held;
        elapsed -= held;
    }
    if (!turntable_state_animating(state)) return;
    if (state->action == TURNTABLE_PERFORM_HEART) advance_gesture(state, elapsed);
    else if (state->action == TURNTABLE_RECENTER) advance_recenter(state, elapsed);
    else advance_wave(state, elapsed);
}

unsigned turntable_state_backlight(const turntable_state_t *state, uint32_t now_ms) {
    if (turntable_state_animating(state)) return 75;
    const uint32_t idle_ms = now_ms - state->last_input_ms;
    // The worn badge remains readable at rest. Other static views can sleep.
    if (state->page == TURNTABLE_PAGE_PROFILE && idle_ms >= TURNTABLE_DIM_AFTER_MS) return 40;
    if (idle_ms >= TURNTABLE_OFF_AFTER_MS) return 0;
    if (idle_ms >= TURNTABLE_DIM_AFTER_MS) return 15;
    return 75;
}

static void show_robot(turntable_state_t *state) {
    if (state->page == TURNTABLE_PAGE_ROBOT) return;
    state->page = TURNTABLE_PAGE_ROBOT;
    state->action = TURNTABLE_ORBIT;
    state->clip = TURNTABLE_WAVE;
    state->frame = state->origin = state->pulse_frame = 0;
    state->phase = state->dissolve_ms = 0;
    state->gesture_ms = 0;
}

static void play_heart(turntable_state_t *state) {
    show_robot(state);
    if (state->action == TURNTABLE_PERFORM_HEART) return;
    // If DOWN was lowering the arms, UP can start from their current pose.
    if (state->clip == TURNTABLE_HEART) {
        state->origin = 0;
        state->gesture_ms = state->frame * TURNTABLE_HEART_STEP_MS;
    } else if (!state->dissolve_ms) {
        state->origin = state->frame;
        state->gesture_ms = 0;
    }
    state->action = TURNTABLE_PERFORM_HEART;
    state->phase = 0;
    advance_gesture(state, 0);
}

static void play_wave(turntable_state_t *state) {
    show_robot(state);
    if (state->action != TURNTABLE_PERFORM_HEART) return;
    if (!state->dissolve_ms) {
        state->origin = state->frame;
        state->gesture_ms = 0;
    }
    state->action = TURNTABLE_RECENTER;
    state->phase = 0;
    advance_recenter(state, 0);
}

void turntable_state_button(turntable_state_t *state, bsp_btn_t key, bsp_btn_ev_t event, uint32_t now_ms) {
    if (key < BSP_BTN_UP || key > BSP_BTN_OK) return;
    const uint8_t key_bit = (uint8_t)(1u << key);
    turntable_state_tick(state, now_ms);
    if (event == BSP_BTN_END) {
        state->wake_buttons &= (uint8_t)~key_bit;
        if (key == BSP_BTN_UP) state->up_presses = 0;
        return;
    }
    if (event != BSP_BTN_PRESS && event != BSP_BTN_CLICK && event != BSP_BTN_DOUBLE) return;
    const bool dimmed = turntable_state_backlight(state, now_ms) != 75;
    state->last_input_ms = now_ms;
    state->intro_ms = 0;
    if (dimmed) state->wake_buttons |= key_bit;

    if (event == BSP_BTN_PRESS) {
        // The driver counts each key independently. UP, DOWN, UP is not a game shortcut.
        if (key == BSP_BTN_UP) {
            if (state->up_presses < 2) ++state->up_presses;
        } else if (state->up_presses == 1) {
            state->up_presses = 0;
        }
        return;
    }
    if (state->wake_buttons & key_bit) return;
    if (event == BSP_BTN_DOUBLE) {
        if (key == BSP_BTN_UP && state->up_presses == 2) state->game_status = TURNTABLE_GAME_OPENING;
        return;
    }

    state->game_status = TURNTABLE_GAME_IDLE;
    switch (key) {
        case BSP_BTN_OK:
            state->page = state->page == TURNTABLE_PAGE_PROFILE ? TURNTABLE_PAGE_CONTACT : TURNTABLE_PAGE_PROFILE;
            break;
        case BSP_BTN_DOWN:
            play_wave(state);
            break;
        case BSP_BTN_UP:
            play_heart(state);
            break;
    }
}
