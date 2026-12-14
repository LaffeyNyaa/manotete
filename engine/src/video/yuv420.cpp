#include "manotete/engine/video/yuv420.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>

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

    std::size_t end = luma + ((chroma_height - 1) * chroma_stride) +
                      (chroma_width * (semi_planar ? 2 : 1));

    if (!semi_planar) {
        end += chroma_stride * (slice_height / 2);
    }

    return end;
}

void convert_rgba_to_yuv420(const core::byte_span destination,
                            const core::const_byte_span rgba,
                            const yuv420_layout &layout, bool semi_planar) {
    const auto luma = [](std::uint8_t red, std::uint8_t green,
                         std::uint8_t blue) {
        // The unsigned shift matches the original signed one because this
        // sum can never go negative.
        const auto scaled = static_cast<std::uint32_t>(
            (66 * red) + (129 * green) + (25 * blue) + 128);

        const int value = static_cast<int>(scaled >> 8u) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto chroma_u = [](std::uint8_t red, std::uint8_t green,
                             std::uint8_t blue) {
        // The 112 * 256 bias keeps the sum non-negative, so the unsigned
        // shift still floors like the original signed one did; folding
        // -112 + 128 leaves the + 16.
        const auto biased = static_cast<std::uint32_t>(
            (-38 * red) - (74 * green) + (112 * blue) + 28800);

        const int value = static_cast<int>(biased >> 8u) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto chroma_v = [](std::uint8_t red, std::uint8_t green,
                             std::uint8_t blue) {
        const auto biased = static_cast<std::uint32_t>(
            (112 * red) - (94 * green) - (18 * blue) + 28800);

        const int value = static_cast<int>(biased >> 8u) + 16;

        return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
    };

    const auto row_stride = static_cast<std::size_t>(layout.stride);
    const auto frame_width = static_cast<std::size_t>(layout.width);
    const auto frame_height = static_cast<std::size_t>(layout.height);
    const std::size_t half_width = frame_width / 2;
    const std::size_t half_height = frame_height / 2;

    const auto slice_height = static_cast<std::size_t>(layout.slice_height);

    // The per-row pixel math is typed for unsigned bytes; the interface
    // keeps opaque byte spans.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    const auto *const rgba8 = std::bit_cast<const std::uint8_t *>(rgba.data());

    const std::span<const std::uint8_t> source{rgba8,
                                               frame_height * frame_width * 4};

    // The encoders write raw frame bytes; the interface keeps opaque byte
    // spans.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    auto *const dst8 = std::bit_cast<std::uint8_t *>(destination.data());

    const std::span<std::uint8_t> target{
        dst8, yuv420_layout_bytes(layout, semi_planar)};

    const auto rgb_at = [](std::span<const std::uint8_t> row,
                           std::size_t column) {
        std::array<std::uint8_t, 4> pixel{};
        std::ranges::copy(row.subspan(column * 4, 4), pixel.begin());

        return std::array<std::uint8_t, 3>{
            pixel.at(0),
            pixel.at(1),
            pixel.at(2),
        };
    };

    const auto average =
        [](std::span<const std::array<std::uint8_t, 3>> pixels) {
            std::array<std::uint8_t, 3> result{};

            for (std::size_t channel = 0; channel < result.size(); ++channel) {
                unsigned int sum = 2u;

                for (const auto &pixel : pixels) {
                    sum += pixel.at(channel);
                }

                result.at(channel) = static_cast<std::uint8_t>(sum / 4u);
            }

            return result;
        };

    for (std::size_t row = 0; row < frame_height; ++row) {
        const std::span row_source =
            source.subspan(row * frame_width * 4, frame_width * 4);

        const std::span luma_row =
            target.subspan(row * row_stride, frame_width);

        std::size_t column = 0;

        for (std::uint8_t &cell : luma_row) {
            const std::array rgb = rgb_at(row_source, column);
            cell = luma(rgb.at(0), rgb.at(1), rgb.at(2));
            ++column;
        }
    }

    const std::span chroma = target.subspan(row_stride * slice_height);

    const std::size_t chroma_stride = semi_planar ? row_stride : row_stride / 2;
    const std::size_t chroma_plane = chroma_stride * (slice_height / 2);

    for (std::size_t row = 0; row < half_height; ++row) {
        const std::span top =
            source.subspan(row * 2 * frame_width * 4, frame_width * 4);

        const std::span bottom =
            source.subspan(((row * 2) + 1) * frame_width * 4, frame_width * 4);

        const std::size_t row_base = row * chroma_stride;

        for (std::size_t column = 0; column < half_width; ++column) {
            const std::size_t left = column * 2;

            const std::array<std::array<std::uint8_t, 3>, 4> quad = {
                rgb_at(top, left),
                rgb_at(top, left + 1),
                rgb_at(bottom, left),
                rgb_at(bottom, left + 1),
            };

            const std::array color = average(quad);
            const auto red = color.at(0);
            const auto green = color.at(1);
            const auto blue = color.at(2);

            if (semi_planar) {
                chroma.subspan(row_base + (column * 2), 1).front() =
                    chroma_u(red, green, blue);

                chroma.subspan(row_base + (column * 2) + 1, 1).front() =
                    chroma_v(red, green, blue);
            } else {
                chroma.subspan(row_base + column, 1).front() =
                    chroma_u(red, green, blue);

                chroma.subspan(row_base + chroma_plane + column, 1).front() =
                    chroma_v(red, green, blue);
            }
        }
    }
}
} // namespace manotete::engine::video::video_detail
