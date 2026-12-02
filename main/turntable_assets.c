#include "turntable_assets.h"
#include <stddef.h>

// Immutable descriptors identify each image independently during LVGL redraws.
extern const uint8_t turntable_frames_start[];
extern const uint8_t turntable_frames_end[];
extern const uint8_t turntable_azimuth[];
extern const uint8_t turntable_azimuth_end[];
extern const uint8_t poke_profile_pixels[], poke_contact_pixels[];

// The personal panels are prepared at LCD resolution and mapped directly from Flash.
#define CARD_IMAGE(pixels, height) { \
    .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, \
                .w = 240, .h = (height), .stride = 240 * 2 }, \
    .data_size = 240 * (height) * 2, .data = (pixels), \
}
const lv_image_dsc_t poke_profile_image = CARD_IMAGE(poke_profile_pixels, 284);
const lv_image_dsc_t poke_contact_image = CARD_IMAGE(poke_contact_pixels, 244);
#undef CARD_IMAGE

#define STRIP_IMAGE(width, height, offset, length) { \
    .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, \
                .flags = LV_IMAGE_FLAGS_USER1, .w = (width), .h = (height), .stride = (width) * 2 }, \
    .data_size = (length), .data = turntable_frames_start + (offset), \
}
#define WAVE_TILE(left, top, width, height, offset, length) { \
    .x = (left), .y = (top), .image = STRIP_IMAGE(width, height, offset, length), \
}
#include "turntable.strips.inc"
#undef WAVE_TILE
#undef STRIP_IMAGE

_Static_assert(sizeof(s_wave_tiles) / sizeof(s_wave_tiles[0]) == TURNTABLE_FRAME_COUNT, "wave frame count");
_Static_assert(sizeof(s_hearts) / sizeof(s_hearts[0]) == TURNTABLE_HEART_FRAME_COUNT, "heart frame count");
_Static_assert(sizeof(s_pulses) / sizeof(s_pulses[0]) == TURNTABLE_PULSE_FRAME_COUNT, "pulse frame count");

bool turntable_assets_valid(void) {
    const lv_image_dsc_t *last = &s_pulses[TURNTABLE_PULSE_FRAME_COUNT - 1];
    return (uintptr_t)last->data + last->data_size == (uintptr_t)turntable_frames_end &&
           (uintptr_t)turntable_azimuth_end - (uintptr_t)turntable_azimuth ==
               TURNTABLE_FRAME_COUNT * sizeof(uint16_t);
}

const lv_image_dsc_t *turntable_assets_pulse(unsigned frame) {
    return frame < TURNTABLE_PULSE_FRAME_COUNT ? &s_pulses[frame] : NULL;
}

unsigned turntable_assets_azimuth(turntable_clip_t clip, unsigned frame) {
    if (clip != TURNTABLE_WAVE || frame >= TURNTABLE_FRAME_COUNT) return 0;
    const uint8_t *angle = turntable_azimuth + 2 * frame;
    return angle[0] | ((unsigned)angle[1] << 8);
}

const turntable_tile_t *turntable_assets_wave_tile(unsigned frame, unsigned band) {
    if (frame >= TURNTABLE_FRAME_COUNT || band >= TURNTABLE_WAVE_BANDS) return NULL;
    return &s_wave_tiles[frame][band];
}

const lv_image_dsc_t *turntable_assets_heart(unsigned frame) {
    return frame < TURNTABLE_HEART_FRAME_COUNT ? &s_hearts[frame] : NULL;
}
