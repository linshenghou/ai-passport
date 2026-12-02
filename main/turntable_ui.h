// Call only in LVGL context or with the BSP LVGL lock held.
#pragma once
#include <stdbool.h>
#include "lvgl.h"
#include "turntable_state.h"

bool turntable_ui_create(void);
void turntable_ui_finish_intro(void);
void turntable_ui_update(const turntable_state_t *state, int battery_percent, bool buttons_ready);
void turntable_ui_destroy(void);
