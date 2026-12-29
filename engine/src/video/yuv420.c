#include "manotete/engine/video/yuv420.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/video/yuv420_types.h"

// A codec this engine configures never asks for more; the bound keeps every
// row offset below inside one 64-bit word so the size arithmetic cannot wrap.
static const int YUV420_MAX_DIMENSION = 16384;

static size_t texel_count(int value) { return value > 0 ? (size_t)value : 0U; }

// The BT.601 limited-range matrix libyuv applied before it was removed: the
// offset sits inside the shift as `16 << 8 + 128` for luma and `128 << 8` for
// chroma, which keeps every intermediate non-negative (so the shift is plain
// floor division) and reproduces libyuv byte for byte. Written as
// `((x + 128) >> 8) + 16` or `((x + 128) >> 8) + 128` the chroma terms would
// round a half step high on every other sample and drift from libyuv.
static uint8_t luma_of(int red, int green, int blue) {
    return (uint8_t)((66 * red + 129 * green + 25 * blue + 0x1080) >> 8);
}

static uint8_t chroma_u_of(int red, int green, int blue) {
    return (uint8_t)((112 * blue - 74 * green - 38 * red + 0x8000) >> 8);
}

static uint8_t chroma_v_of(int red, int green, int blue) {
    return (uint8_t)((112 * red - 94 * green - 18 * blue + 0x8000) >> 8);
}

static size_t chroma_stride_of(size_t row_stride, bool semi_planar) {
    return semi_planar ? row_stride : row_stride / 2U;
}

size_t mano_yuv420_frame_bytes(int width, int height) {
    return texel_count(width) * texel_count(height) * 3U / 2U;
}

int mano_yuv420_aligned_dimension(int value) {
    const int alignment = MANO_YUV420_ALIGNMENT;
    return (value + alignment - 1) / alignment * alignment;
}

size_t mano_yuv420_layout_bytes(mano_yuv420_layout_t layout, bool semi_planar) {
    const size_t row_stride = texel_count(layout.stride);
    const size_t frame_width = texel_count(layout.width);
    const size_t frame_height = texel_count(layout.height);
    const size_t slice_height = texel_count(layout.slice_height);

    const size_t luma = row_stride * slice_height;

    if (frame_height == 0U) {
        return luma;
    }

    // Subsampled chroma is rounded up, not down: a picture one texel wide or
    // tall still owns one partial chroma sample, and a zero height would
    // subtract one from an unsigned row count and report a size no buffer can
    // satisfy.
    const size_t chroma_width = (frame_width + 1U) / 2U;
    const size_t chroma_height = (frame_height + 1U) / 2U;

    const size_t chroma_stride = chroma_stride_of(row_stride, semi_planar);
    const size_t chroma_planes = (slice_height + 1U) / 2U;

    size_t end = luma + ((chroma_height - 1U) * chroma_stride) +
                 (chroma_width * (semi_planar ? 2U : 1U));

    if (!semi_planar) {
        end += chroma_stride * chroma_planes;
    }

    return end;
}

// libyuv averages the 2x2 box before applying the BT.601 matrix and rounds
// that average to nearest rather than truncating: `(sum + 2) >> 2` for a full
// box and `(sum + 1) >> 1` when an edge pixel repeats for a missing neighbour,
// which is the `+ divisor / 2` step below. The absent bottom row repeats the
// top one in libyuv's odd-height path, the same as `bottom == top`.
static void average_chroma_block(const uint8_t *top, const uint8_t *bottom,
                                 bool has_bottom, bool has_right, size_t offset,
                                 int *red, int *green, int *blue) {
    const uint8_t *const left = top + offset;
    int sum_red = left[0];
    int sum_green = left[1];
    int sum_blue = left[2];

    if (has_right) {
        sum_red += left[4];
        sum_green += left[5];
        sum_blue += left[6];
    }

    if (has_bottom) {
        const uint8_t *const lower = bottom + offset;
        sum_red += lower[0];
        sum_green += lower[1];
        sum_blue += lower[2];

        if (has_right) {
            sum_red += lower[4];
            sum_green += lower[5];
            sum_blue += lower[6];
        }
    }

    const int divisor = (has_bottom ? 2 : 1) * (has_right ? 2 : 1);
    const int rounding = divisor / 2;

    *red = (sum_red + rounding) / divisor;
    *green = (sum_green + rounding) / divisor;
    *blue = (sum_blue + rounding) / divisor;
}

void mano_yuv420_convert(uint8_t *destination, size_t destination_size,
                         const uint8_t *rgba, size_t rgba_size,
                         mano_yuv420_layout_t layout, bool semi_planar) {
    const size_t row_stride = texel_count(layout.stride);
    const size_t frame_width = texel_count(layout.width);
    const size_t frame_height = texel_count(layout.height);
    const size_t slice_height = texel_count(layout.slice_height);

    if (row_stride == 0U || frame_width == 0U || frame_height == 0U ||
        destination == NULL || rgba == NULL) {
        return;
    }

    if (layout.width > YUV420_MAX_DIMENSION ||
        layout.height > YUV420_MAX_DIMENSION ||
        layout.stride > YUV420_MAX_DIMENSION ||
        layout.slice_height > YUV420_MAX_DIMENSION) {
        return;
    }

    const size_t source_bytes = texel_count(layout.width) * frame_height * 4U;

    const size_t needed = mano_yuv420_layout_bytes(layout, semi_planar);

    if (rgba_size < source_bytes || destination_size < needed) {
        return;
    }

    const size_t source_stride = frame_width * 4U;

    uint8_t *const luma = destination;
    uint8_t *const chroma = luma + row_stride * slice_height;
    const size_t chroma_stride = chroma_stride_of(row_stride, semi_planar);

    // Only planar I420 owns a second chroma plane; NV12 interleaves both into
    // the single region above, which never covers that farther offset.
    uint8_t *const second_plane =
        semi_planar ? NULL : chroma + chroma_stride * (slice_height / 2U);

    for (size_t row = 0U; row < frame_height; ++row) {
        const uint8_t *const source = rgba + row * source_stride;
        uint8_t *const target = luma + row * row_stride;

        // Columns past the frame width are alignment padding, left as the
        // codec handed them over.
        for (size_t column = 0U; column < frame_width; ++column) {
            const uint8_t *const texel = source + column * 4U;
            target[column] = luma_of(texel[0], texel[1], texel[2]);
        }
    }

    const size_t chroma_width = (frame_width + 1U) / 2U;
    const size_t chroma_height = (frame_height + 1U) / 2U;

    for (size_t row = 0U; row < chroma_height; ++row) {
        const size_t top_row = row * 2U;
        const bool has_bottom = top_row + 1U < frame_height;
        const uint8_t *const top = rgba + top_row * source_stride;
        const uint8_t *const bottom = has_bottom ? top + source_stride : top;
        uint8_t *const u_row = chroma + row * chroma_stride;

        for (size_t column = 0U; column < chroma_width; ++column) {
            const bool has_right = column * 2U + 1U < frame_width;
            int red = 0;
            int green = 0;
            int blue = 0;

            average_chroma_block(top, bottom, has_bottom, has_right,
                                 column * 8U, &red, &green, &blue);

            const uint8_t u = chroma_u_of(red, green, blue);
            const uint8_t v = chroma_v_of(red, green, blue);

            if (semi_planar) {
                if (column * 2U + 1U < chroma_stride) {
                    u_row[column * 2U] = u;
                    u_row[column * 2U + 1U] = v;
                }
            } else if (column < chroma_stride) {
                u_row[column] = u;
                second_plane[row * chroma_stride + column] = v;
            }
        }
    }
}
