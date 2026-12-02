#pragma once
#include <stdbool.h>
#include "lvgl.h"

bool taku_assets_valid(void);
const lv_image_dsc_t *taku_assets_frame(unsigned frame);
