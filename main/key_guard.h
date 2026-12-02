// Suppress the complete button gesture that woke the badge from deep sleep.
#pragma once

#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

enum {
    KEY_GUARD_IDLE,
    KEY_GUARD_WAITING,
    KEY_GUARD_FIRST_KEY,
};

typedef struct {
    // Zero-initialized at startup. Once observed, a BSP key owns the guard until END.
    atomic_uint state;
    int64_t deadline_us;
} key_guard_t;

static inline bool key_guard_is_armed(const key_guard_t *g) {
    return atomic_load(&g->state) != KEY_GUARD_IDLE;
}

// Called once on key-wake boot, before the button callbacks are registered.
static inline void key_guard_arm(key_guard_t *g, int64_t now_us, int64_t timeout_us) {
    g->deadline_us = now_us + timeout_us;
    atomic_store(&g->state, KEY_GUARD_WAITING);
}

// Physical release precedes click classification. Suppress the owning key's
// click, double click, or long press through its final END event, inclusive.
static inline bool key_guard_consume(key_guard_t *g, unsigned key, bool gesture_ended, int64_t now_us) {
    const unsigned owner = KEY_GUARD_FIRST_KEY + key;
    unsigned state = atomic_load(&g->state);
    if (state == KEY_GUARD_WAITING &&
        atomic_compare_exchange_strong(&g->state, &state, owner)) {
        state = owner;
    }
    if (state == KEY_GUARD_IDLE) return false;
    if (now_us >= g->deadline_us || (gesture_ended && state == owner)) {
        atomic_store(&g->state, KEY_GUARD_IDLE);
    }
    return true;
}

// If the waking key was released before the driver observed it, there will
// be no END. A post-init sample may disarm only while no event has claimed
// the guard: hardware can already be released while classification is pending.
static inline void key_guard_sync_released(key_guard_t *g, bool released) {
    if (released) {
        unsigned waiting = KEY_GUARD_WAITING;
        atomic_compare_exchange_strong(&g->state, &waiting, KEY_GUARD_IDLE);
    }
}
