#pragma once
#include <stdbool.h>
#include "lvgl.h"
#include "turntable_state.h"

bool turntable_assets_valid(void);
extern const lv_image_dsc_t poke_profile_image, poke_contact_image;
unsigned turntable_assets_azimuth(turntable_clip_t clip, unsigned frame);
enum { TURNTABLE_WAVE_BANDS = 2 };
typedef struct {
    uint8_t x;
    uint8_t y;
    lv_image_dsc_t image;
} turntable_tile_t;

const turntable_tile_t *turntable_assets_wave_tile(unsigned frame, unsigned band);
const lv_image_dsc_t *turntable_assets_heart(unsigned frame);
const lv_image_dsc_t *turntable_assets_pulse(unsigned frame);
