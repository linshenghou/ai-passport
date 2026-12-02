#include <assert.h>
#include <stdio.h>

#include "key_guard.h"

enum { UP, DOWN, OK };

int main(void) {
    key_guard_t g = {0};
    assert(!key_guard_is_armed(&g));
    assert(!key_guard_consume(&g, OK, false, 0));

    // An unseen wake press can be released before the driver is initialized.
    key_guard_arm(&g, 1000, 10000);
    key_guard_sync_released(&g, true);
    assert(!key_guard_is_armed(&g));
    assert(!key_guard_consume(&g, UP, false, 1500));

    // The physical sample can also arrive after a driver's PRESS or RELEASE.
    // Neither a released level nor another button's END owns that wake gesture.
    key_guard_arm(&g, 1000, 10000);
    key_guard_sync_released(&g, false);
    assert(key_guard_is_armed(&g));
    assert(key_guard_consume(&g, UP, false, 1500));
    key_guard_sync_released(&g, true);
    assert(key_guard_consume(&g, DOWN, false, 1800));
    assert(key_guard_consume(&g, DOWN, true, 1900));
    assert(key_guard_is_armed(&g));
    assert(key_guard_consume(&g, UP, false, 2100)); // CLICK / DOUBLE
    assert(key_guard_consume(&g, UP, true, 2100));  // END
    assert(!key_guard_is_armed(&g));
    assert(!key_guard_consume(&g, OK, false, 2600));

    // If END is the first observed event, consume that END and disarm.
    key_guard_arm(&g, 1000, 10000);
    assert(key_guard_consume(&g, OK, true, 2500));
    assert(!key_guard_is_armed(&g));

    // A stuck key or absent END unblocks at the exact deadline. The event
    // that reaches the deadline is consumed even when another key sent it.
    key_guard_arm(&g, 1000, 10000);
    assert(key_guard_consume(&g, OK, false, 10999));
    assert(key_guard_is_armed(&g));
    assert(key_guard_consume(&g, UP, false, 11000));
    assert(!key_guard_is_armed(&g));
    assert(!key_guard_consume(&g, OK, true, 11001));

    key_guard_arm(&g, 1000, 10000);
    assert(key_guard_consume(&g, DOWN, false, 12000));
    assert(!key_guard_is_armed(&g));

    puts("Deep-sleep wake key ownership, gesture end, sampling and timeout: PASS");
    return 0;
}
