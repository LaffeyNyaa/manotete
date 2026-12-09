#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace manotete::engine::video::video_detail {

/** Alignment codecs commonly request for raw luma row strides and slice
 * heights. */
constexpr int yuv420_alignment = 32;

/** Byte size of a tightly packed 8-bit 4:2:0 frame; NV12 and I420 store the
 * same amount. */
constexpr std::size_t yuv420_frame_bytes(int width, int height) {
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
           3u / 2u;
}

/** Rounds a frame dimension up to the stride/slice-height alignment encoders
 * expect. */
constexpr int yuv420_aligned_dimension(int value) {
    return (value + yuv420_alignment - 1) / yuv420_alignment * yuv420_alignment;
}

/** Bytes needed for one raw frame stored with the codec's own luma row stride
    and slice height: the chroma planes start at `stride * slice_height`, NV12
    steps its interleaved rows by `stride`, and I420 steps half-stride planes.
 */
constexpr std::size_t yuv420_layout_bytes(int width, int height, int stride,
                                          int slice_height, bool semi_planar) {
    const std::size_t row_stride = static_cast<std::size_t>(stride);

    const std::size_t luma =
        row_stride * static_cast<std::size_t>(slice_height);

    const std::size_t chroma_width = static_cast<std::size_t>(width) / 2;
    const std::size_t chroma_height = static_cast<std::size_t>(height) / 2;
    const std::size_t chroma_stride = semi_planar ? row_stride : row_stride / 2;

    std::size_t end = luma + (chroma_height - 1) * chroma_stride +
                      chroma_width * (semi_planar ? 2 : 1);

    if (!semi_planar) {
        end += chroma_stride * (static_cast<std::size_t>(slice_height) / 2);
    }

    return end;
}

/** Converts tightly packed top-left RGBA8 rows into an 8-bit 4:2:0 frame in
    the BT.601 limited range the platform encoders expect. The destination
    steps luma rows by `stride`, starts chroma at `stride * slice_height`, and
    leaves any alignment padding untouched; `semi_planar` selects NV12
    (interleaved U then V) instead of I420. */
inline void convert_rgba_to_yuv420(std::uint8_t *destination,
                                   const std::uint8_t *rgba, int width,
                                   int height, int stride, int slice_height,
                                   bool semi_planar) {
    const auto luma = [](std::uint8_t red, std::uint8_t green,
                         std::uint8_t blue) {
        const int value =
            ((66 * red + 129 * green + 25 * blue + 128) >> 8) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto chroma_u = [](std::uint8_t red, std::uint8_t green,
                             std::uint8_t blue) {
        const int value =
            ((-38 * red - 74 * green + 112 * blue + 128) >> 8) + 128;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto chroma_v = [](std::uint8_t red, std::uint8_t green,
                             std::uint8_t blue) {
        const int value =
            ((112 * red - 94 * green - 18 * blue + 128) >> 8) + 128;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const std::size_t row_stride = static_cast<std::size_t>(stride);
    const std::size_t frame_width = static_cast<std::size_t>(width);
    const std::size_t frame_height = static_cast<std::size_t>(height);
    const std::size_t half_width = frame_width / 2;
    const std::size_t half_height = frame_height / 2;

    for (std::size_t row = 0; row < frame_height; ++row) {
        const std::uint8_t *source = rgba + row * frame_width * 4;
        std::uint8_t *luma_row = destination + row * row_stride;

        for (std::size_t column = 0; column < frame_width; ++column) {
            luma_row[column] = luma(source[column * 4], source[column * 4 + 1],
                                    source[column * 4 + 2]);
        }
    }

    std::uint8_t *chroma =
        destination + row_stride * static_cast<std::size_t>(slice_height);

    const std::size_t chroma_stride = semi_planar ? row_stride : row_stride / 2;

    const std::size_t chroma_plane =
        chroma_stride * (static_cast<std::size_t>(slice_height) / 2);

    for (std::size_t row = 0; row < half_height; ++row) {
        const std::uint8_t *top = rgba + row * 2 * frame_width * 4;
        const std::uint8_t *bottom = top + frame_width * 4;
        std::uint8_t *u_row = chroma + row * chroma_stride;
        std::uint8_t *v_row = u_row + chroma_plane;

        for (std::size_t column = 0; column < half_width; ++column) {
            const std::size_t source = column * 2 * 4;

            const std::uint8_t red = static_cast<std::uint8_t>(
                (top[source] + top[source + 4] + bottom[source] +
                 bottom[source + 4] + 2u) /
                4u);

            const std::uint8_t green = static_cast<std::uint8_t>(
                (top[source + 1] + top[source + 5] + bottom[source + 1] +
                 bottom[source + 5] + 2u) /
                4u);

            const std::uint8_t blue = static_cast<std::uint8_t>(
                (top[source + 2] + top[source + 6] + bottom[source + 2] +
                 bottom[source + 6] + 2u) /
                4u);

            if (semi_planar) {
                u_row[column * 2] = chroma_u(red, green, blue);
                u_row[column * 2 + 1] = chroma_v(red, green, blue);
            } else {
                u_row[column] = chroma_u(red, green, blue);
                v_row[column] = chroma_v(red, green, blue);
            }
        }
    }
}

} // namespace manotete::engine::video::video_detail
