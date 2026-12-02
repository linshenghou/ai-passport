#include "taku_assets.h"
#include "taku_state.h"
#include <stddef.h>

// Linked directly into .rodata: the MCU reads image rows from mapped Flash.
// Separate immutable descriptors keep LVGL's image cache keys frame-specific.
extern const uint8_t taku_frames_start[];
extern const uint8_t taku_frames_end[];
#define FRAME(n) { \
    .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, \
                .w = TAKU_FRAME_WIDTH, .h = TAKU_FRAME_HEIGHT, \
                .stride = TAKU_FRAME_WIDTH * 2 }, \
    .data_size = TAKU_FRAME_BYTES, \
    .data = taku_frames_start + (n) * TAKU_FRAME_BYTES, \
}
static const lv_image_dsc_t s_frames[TAKU_FRAME_COUNT] = {
    FRAME(0), FRAME(1), FRAME(2), FRAME(3), FRAME(4), FRAME(5),
    FRAME(6), FRAME(7), FRAME(8), FRAME(9), FRAME(10), FRAME(11),
    FRAME(12), FRAME(13), FRAME(14), FRAME(15), FRAME(16), FRAME(17),
    FRAME(18), FRAME(19), FRAME(20), FRAME(21), FRAME(22), FRAME(23),
    FRAME(24), FRAME(25), FRAME(26), FRAME(27), FRAME(28), FRAME(29),
    FRAME(30), FRAME(31), FRAME(32), FRAME(33), FRAME(34), FRAME(35),
    FRAME(36), FRAME(37), FRAME(38), FRAME(39), FRAME(40), FRAME(41),
    FRAME(42), FRAME(43), FRAME(44), FRAME(45), FRAME(46), FRAME(47),
    FRAME(48), FRAME(49), FRAME(50), FRAME(51), FRAME(52), FRAME(53),
    FRAME(54), FRAME(55), FRAME(56), FRAME(57), FRAME(58), FRAME(59),
    FRAME(60), FRAME(61), FRAME(62), FRAME(63), FRAME(64), FRAME(65),
    FRAME(66), FRAME(67), FRAME(68), FRAME(69), FRAME(70), FRAME(71),
};
#undef FRAME

bool taku_assets_valid(void) {
    return (size_t)(taku_frames_end - taku_frames_start) ==
           (size_t)TAKU_FRAME_COUNT * TAKU_FRAME_BYTES;
}

const lv_image_dsc_t *taku_assets_frame(unsigned frame) {
    return frame < TAKU_FRAME_COUNT ? &s_frames[frame] : NULL;
}
