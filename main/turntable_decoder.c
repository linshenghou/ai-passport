#include "turntable_decoder.h"
#include "turntable_state.h"
#include "lvgl.h"
#include "src/draw/lv_image_decoder_private.h"
#include "src/libs/lz4/lz4.h"

enum { STRIP_ROWS = 8, OFFSET_BYTES = 4 };

extern const uint8_t turntable_frames_start[];
extern const uint8_t turntable_frames_end[];

// Each tightly packed image starts with one little-endian offset per strip,
// followed by an end offset. Even the index can be unaligned in mapped Flash.
static uint32_t strip_offset(const uint8_t *data, unsigned index) {
    const uint8_t *p = data + index * OFFSET_BYTES;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static lv_result_t strip_info(lv_image_decoder_t *decoder, lv_image_decoder_dsc_t *session,
                              lv_image_header_t *header) {
    (void)decoder;
    if (session->src_type != LV_IMAGE_SRC_VARIABLE) return LV_RESULT_INVALID;
    const lv_image_dsc_t *image = session->src;
    const uintptr_t address = (uintptr_t)image->data;
    if (image->header.magic != LV_IMAGE_HEADER_MAGIC || image->header.cf != LV_COLOR_FORMAT_RGB565 ||
        !(image->header.flags & LV_IMAGE_FLAGS_USER1) || address < (uintptr_t)turntable_frames_start ||
        address >= (uintptr_t)turntable_frames_end) return LV_RESULT_INVALID;
    *header = image->header;
    return LV_RESULT_OK;
}

static lv_result_t strip_open(lv_image_decoder_t *decoder, lv_image_decoder_dsc_t *session) {
    (void)decoder;
    const lv_image_dsc_t *image = session->src;
    const unsigned width = image->header.w, height = image->header.h;
    const unsigned strips = (height + STRIP_ROWS - 1) / STRIP_ROWS;
    const unsigned index_bytes = (strips + 1) * OFFSET_BYTES;
    if (!width || width > TURNTABLE_FRAME_WIDTH || !height || height > TURNTABLE_FRAME_HEIGHT ||
        image->header.stride != 2 * width || image->data_size <= index_bytes ||
        image->data_size > (uintptr_t)turntable_frames_end - (uintptr_t)image->data ||
        strip_offset(image->data, 0) != index_bytes ||
        strip_offset(image->data, strips) != image->data_size) return LV_RESULT_INVALID;

    // Each open session owns its buffer, including during a wave/heart crossfade.
    session->user_data = lv_draw_buf_create(width, LV_MIN(height, STRIP_ROWS),
                                            LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    return session->user_data ? LV_RESULT_OK : LV_RESULT_INVALID;
}

static lv_result_t strip_get_area(lv_image_decoder_t *decoder, lv_image_decoder_dsc_t *session,
                                  const lv_area_t *clip, lv_area_t *decoded) {
    (void)decoder;
    const lv_image_dsc_t *image = session->src;
    const int width = image->header.w, height = image->header.h;
    const int y = decoded->y1 == LV_COORD_MIN ? LV_MAX(clip->y1, 0) : decoded->y2 + 1;
    session->decoded = NULL;
    if (y >= height || y > clip->y2 || clip->x2 < 0 || clip->x1 >= width) return LV_RESULT_INVALID;

    const unsigned strip = (unsigned)y / STRIP_ROWS;
    const int top = (int)strip * STRIP_ROWS;
    const int rows = LV_MIN(STRIP_ROWS, height - top);
    const int raw_size = width * 2 * rows;
    const uint32_t start = strip_offset(image->data, strip);
    const uint32_t end = strip_offset(image->data, strip + 1);
    if (start < strip_offset(image->data, 0) || end <= start || end > image->data_size ||
        end - start > (uint32_t)raw_size) return LV_RESULT_INVALID;

    lv_draw_buf_t *buf = session->user_data;
    if (!lv_draw_buf_reshape(buf, LV_COLOR_FORMAT_RGB565, width, rows, width * 2)) return LV_RESULT_INVALID;
    const uint8_t *src = image->data + start;
    const int stored_size = (int)(end - start);
    if (stored_size == raw_size) {
        lv_memcpy(buf->data, src, raw_size);
    } else if (LZ4_decompress_safe((const char *)src, (char *)buf->data, stored_size, raw_size) != raw_size) {
        return LV_RESULT_INVALID;
    }
    if (session->args.stride_align && lv_draw_buf_adjust_stride(buf, LV_STRIDE_AUTO) != LV_RESULT_OK)
        return LV_RESULT_INVALID;
    if (session->args.flush_cache) lv_draw_buf_flush_cache(buf, NULL);

    // LVGL intersects the returned strip with its clip before blending. Reporting
    // the strip's real origin keeps the source aligned on partially visible rows.
    *decoded = (lv_area_t){ .x1 = 0, .y1 = top, .x2 = width - 1, .y2 = top + rows - 1 };
    session->decoded = buf;
    return LV_RESULT_OK;
}

static void strip_close(lv_image_decoder_t *decoder, lv_image_decoder_dsc_t *session) {
    (void)decoder;
    lv_draw_buf_destroy(session->user_data);
    session->user_data = NULL;
    session->decoded = NULL;
}

bool turntable_decoder_register(void) {
    for (lv_image_decoder_t *d = lv_image_decoder_get_next(NULL); d; d = lv_image_decoder_get_next(d)) {
        if (d->info_cb == strip_info) return true;
    }
    lv_image_decoder_t *decoder = lv_image_decoder_create();
    if (!decoder) return false;
    decoder->name = "turntable LZ4 strips";
    lv_image_decoder_set_info_cb(decoder, strip_info);
    lv_image_decoder_set_open_cb(decoder, strip_open);
    lv_image_decoder_set_get_area_cb(decoder, strip_get_area);
    lv_image_decoder_set_close_cb(decoder, strip_close);
    return true;
}
