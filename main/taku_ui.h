// Call only in LVGL context or with the BSP LVGL lock held.
#pragma once
#include <stdbool.h>
#include "lvgl.h"
#include "taku_state.h"

bool taku_ui_create(void);
void taku_ui_update(const taku_state_t *state, int battery_percent, bool buttons_ready);
void taku_ui_destroy(void);
lv_obj_t *taku_ui_screen(void);
