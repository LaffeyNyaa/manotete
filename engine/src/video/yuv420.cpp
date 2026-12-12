#include "manotete/engine/video/yuv420.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace manotete::engine::video::video_detail {
std::size_t yuv420_frame_bytes(int width, int height) {
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
           3u / 2u;
}

int yuv420_aligned_dimension(int value) {
    return (value + yuv420_alignment - 1) / yuv420_alignment * yuv420_alignment;
}

std::size_t yuv420_layout_bytes(const yuv420_layout &layout, bool semi_planar) {
    const auto row_stride = static_cast<std::size_t>(layout.stride);
    const auto frame_width = static_cast<std::size_t>(layout.width);
    const auto frame_height = static_cast<std::size_t>(layout.height);

    const auto slice_height = static_cast<std::size_t>(layout.slice_height);

    const std::size_t luma = row_stride * slice_height;
    const std::size_t chroma_width = frame_width / 2;
    const std::size_t chroma_height = frame_height / 2;
    const std::size_t chroma_stride = semi_planar ? row_stride : row_stride / 2;

    std::size_t end = luma + (chroma_height - 1) * chroma_stride +
                      chroma_width * (semi_planar ? 2 : 1);

    if (!semi_planar) {
        end += chroma_stride * (slice_height / 2);
    }

    return end;
}

void convert_rgba_to_yuv420(std::uint8_t *destination, const std::uint8_t *rgba,
                            const yuv420_layout &layout, bool semi_planar) {
    const auto luma = [](std::uint8_t red, std::uint8_t green,
                         std::uint8_t blue) {
        // The unsigned shift matches the original signed one because this
        // sum can never go negative.
        const auto scaled = static_cast<std::uint32_t>(66 * red + 129 * green +
                                                       25 * blue + 128);

        const int value = static_cast<int>(scaled >> 8U) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto chroma_u = [](std::uint8_t red, std::uint8_t green,
                             std::uint8_t blue) {
        // The 112 * 256 bias keeps the sum non-negative, so the unsigned
        // shift still floors like the original signed one did; folding
        // -112 + 128 leaves the + 16.
        const auto biased = static_cast<std::uint32_t>(-38 * red - 74 * green +
                                                       112 * blue + 28800);

        const int value = static_cast<int>(biased >> 8U) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto chroma_v = [](std::uint8_t red, std::uint8_t green,
                             std::uint8_t blue) {
        const auto biased = static_cast<std::uint32_t>(112 * red - 94 * green -
                                                       18 * blue + 28800);

        const int value = static_cast<int>(biased >> 8U) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto row_stride = static_cast<std::size_t>(layout.stride);
    const auto frame_width = static_cast<std::size_t>(layout.width);
    const auto frame_height = static_cast<std::size_t>(layout.height);
    const std::size_t half_width = frame_width / 2;
    const std::size_t half_height = frame_height / 2;

    const auto slice_height = static_cast<std::size_t>(layout.slice_height);

    for (std::size_t row = 0; row < frame_height; ++row) {
        const std::uint8_t *source = rgba + row * frame_width * 4;
        std::uint8_t *luma_row = destination + row * row_stride;

        for (std::size_t column = 0; column < frame_width; ++column) {
            luma_row[column] = luma(source[column * 4], source[column * 4 + 1],
                                    source[column * 4 + 2]);
        }
    }

    std::uint8_t *chroma = destination + row_stride * slice_height;

    const std::size_t chroma_stride = semi_planar ? row_stride : row_stride / 2;
    const std::size_t chroma_plane = chroma_stride * (slice_height / 2);

    for (std::size_t row = 0; row < half_height; ++row) {
        const std::uint8_t *top = rgba + row * 2 * frame_width * 4;
        const std::uint8_t *bottom = top + frame_width * 4;
        std::uint8_t *u_row = chroma + row * chroma_stride;
        std::uint8_t *v_row = u_row + chroma_plane;

        for (std::size_t column = 0; column < half_width; ++column) {
            const std::size_t source = column * 2 * 4;

            const auto red = static_cast<std::uint8_t>(
                (top[source] + top[source + 4] + bottom[source] +
                 bottom[source + 4] + 2u) /
                4u);

            const auto green = static_cast<std::uint8_t>(
                (top[source + 1] + top[source + 5] + bottom[source + 1] +
                 bottom[source + 5] + 2u) /
                4u);

            const auto blue = static_cast<std::uint8_t>(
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
