#include "manotete/engine/video/yuv420.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::video::video_detail {
namespace {
/// A layout count measured in texels: a hostile negative reads as nothing,
/// because the unsigned cast would otherwise turn it into an enormous size.
std::size_t texel_count(int value) {
    return value > 0 ? static_cast<std::size_t>(value) : 0;
}

/// BT.601 luma of one texel.
std::uint8_t yuv_luma(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    // The unsigned shift matches the original signed one because this
    // sum can never go negative.
    const auto scaled = static_cast<std::uint32_t>((66 * red) + (129 * green) +
                                                   (25 * blue) + 128);

    const int value = static_cast<int>(scaled >> 8U) + 16;

    return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
}

/// BT.601 blue-difference chroma of one already averaged block.
std::uint8_t yuv_chroma_u(std::uint8_t red, std::uint8_t green,
                          std::uint8_t blue) {
    // The 112 * 256 bias keeps the sum non-negative, so the unsigned
    // shift still floors like the original signed one did; folding
    // -112 + 128 leaves the + 16.
    const auto biased = static_cast<std::uint32_t>((-38 * red) - (74 * green) +
                                                   (112 * blue) + 28800);

    const int value = static_cast<int>(biased >> 8U) + 16;

    return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
}

/// BT.601 red-difference chroma of one already averaged block.
std::uint8_t yuv_chroma_v(std::uint8_t red, std::uint8_t green,
                          std::uint8_t blue) {
    const auto biased = static_cast<std::uint32_t>((112 * red) - (94 * green) -
                                                   (18 * blue) + 28800);

    const int value = static_cast<int>(biased >> 8U) + 16;

    return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
}

/// The RGB triple of the texel at `column` of a row of tightly packed RGBA.
std::array<std::uint8_t, 3> rgb_at(std::span<const std::uint8_t> row,
                                   std::size_t column) {
    std::array<std::uint8_t, 4> pixel{};
    std::ranges::copy(row.subspan(column * 4, 4), pixel.begin());

    return std::array<std::uint8_t, 3>{
        pixel.at(0),
        pixel.at(1),
        pixel.at(2),
    };
}

/// The colour one chroma sample stands for: the average of its 2x2 block.
std::array<std::uint8_t, 3>
average_rgb(std::span<const std::array<std::uint8_t, 3>, 4> pixels) {
    std::array<std::uint8_t, 3> result{};

    for (std::size_t channel = 0; channel < result.size(); ++channel) {
        unsigned int sum = 2U;

        for (const auto &pixel : pixels) {
            sum += pixel.at(channel);
        }

        result.at(channel) = static_cast<std::uint8_t>(sum / 4U);
    }

    return result;
}

/// Where each plane of one output frame begins, derived once from the layout so
/// the two passes read their own slice without recomputing strides, and so a
/// width never reaches the place the height belongs.
struct plane_plan {
    std::size_t row_stride = 0;
    std::size_t frame_width = 0;
    std::size_t frame_height = 0;
    std::size_t slice_height = 0;
    std::size_t chroma_stride = 0;
    std::size_t chroma_plane = 0;
    bool semi_planar = false;
};

plane_plan plan_for(const yuv420_layout &layout, bool semi_planar) {
    const std::size_t row_stride = texel_count(layout.stride);

    return plane_plan{
        .row_stride = row_stride,
        .frame_width = texel_count(layout.width),
        .frame_height = texel_count(layout.height),
        .slice_height = texel_count(layout.slice_height),
        .chroma_stride = semi_planar ? row_stride : row_stride / 2,
        .chroma_plane = (semi_planar ? row_stride : row_stride / 2) *
                        (texel_count(layout.slice_height) / 2),
        .semi_planar = semi_planar,
    };
}

/// Fills the luma plane, one source row at a time, without touching chroma.
void write_luma(std::span<std::uint8_t> target,
                std::span<const std::uint8_t> source, const plane_plan &plan) {
    for (std::size_t row = 0; row < plan.frame_height; ++row) {
        const std::span row_source =
            source.subspan(row * plan.frame_width * 4, plan.frame_width * 4);

        const std::span luma_row =
            target.subspan(row * plan.row_stride, plan.frame_width);

        std::size_t column = 0;

        for (std::uint8_t &cell : luma_row) {
            const std::array rgb = rgb_at(row_source, column);
            cell = yuv_luma(rgb.at(0), rgb.at(1), rgb.at(2));
            ++column;
        }
    }
}

/// Fills both chroma planes from the 2x2 blocks of the source. NV12 keeps the
/// two samples adjacent in one interleaved run; planar keeps them in separate
/// planes a whole `chroma_plane` apart.
void write_chroma(std::span<std::uint8_t> chroma,
                  std::span<const std::uint8_t> source,
                  const plane_plan &plan) {
    const std::size_t half_width = plan.frame_width / 2;
    const std::size_t half_height = plan.frame_height / 2;

    for (std::size_t row = 0; row < half_height; ++row) {
        const std::span top = source.subspan(row * 2 * plan.frame_width * 4,
                                             plan.frame_width * 4);

        const std::span bottom = source.subspan(
            ((row * 2) + 1) * plan.frame_width * 4, plan.frame_width * 4);

        const std::size_t row_base = row * plan.chroma_stride;

        for (std::size_t column = 0; column < half_width; ++column) {
            const std::size_t left = column * 2;

            const std::array<std::array<std::uint8_t, 3>, 4> quad = {
                rgb_at(top, left),
                rgb_at(top, left + 1),
                rgb_at(bottom, left),
                rgb_at(bottom, left + 1),
            };

            const std::array color = average_rgb(quad);

            const std::uint8_t u =
                yuv_chroma_u(color.at(0), color.at(1), color.at(2));

            const std::uint8_t v =
                yuv_chroma_v(color.at(0), color.at(1), color.at(2));

            if (plan.semi_planar) {
                chroma.subspan(row_base + (column * 2), 1).front() = u;
                chroma.subspan(row_base + (column * 2) + 1, 1).front() = v;
            } else {
                chroma.subspan(row_base + column, 1).front() = u;

                chroma.subspan(row_base + plan.chroma_plane + column, 1)
                    .front() = v;
            }
        }
    }
}
} // namespace

std::size_t yuv420_frame_bytes(int width, int height) {
    return texel_count(width) * texel_count(height) * 3U / 2U;
}

int yuv420_aligned_dimension(int value) {
    return (value + yuv420_alignment - 1) / yuv420_alignment * yuv420_alignment;
}

std::size_t yuv420_layout_bytes(const yuv420_layout &layout, bool semi_planar) {
    const auto row_stride = texel_count(layout.stride);
    const auto frame_width = texel_count(layout.width);
    const auto frame_height = texel_count(layout.height);
    const auto slice_height = texel_count(layout.slice_height);

    const std::size_t luma = row_stride * slice_height;

    if (frame_height == 0) {
        return luma;
    }

    const std::size_t chroma_width = frame_width / 2;

    // Subsampled chroma is rounded up, not down: a picture one texel tall still
    // owns one partial chroma row, and a zero height would subtract one from an
    // unsigned row count and report a size no buffer can satisfy.
    const std::size_t chroma_height = (frame_height + 1) / 2;

    const std::size_t chroma_stride = semi_planar ? row_stride : row_stride / 2;
    const std::size_t chroma_planes = (slice_height + 1) / 2;

    std::size_t end = luma + ((chroma_height - 1) * chroma_stride) +
                      (chroma_width * (semi_planar ? 2 : 1));

    if (!semi_planar) {
        end += chroma_stride * chroma_planes;
    }

    return end;
}

void convert_rgba_to_yuv420(const core::byte_span destination,
                            const core::const_byte_span rgba,
                            const yuv420_layout &layout, bool semi_planar) {
    const plane_plan plan = plan_for(layout, semi_planar);

    // The per-row pixel math is typed for unsigned bytes; the interface
    // keeps opaque byte spans.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    const auto *const rgba8 = std::bit_cast<const std::uint8_t *>(rgba.data());

    const std::span<const std::uint8_t> source{rgba8, plan.frame_height *
                                                          plan.frame_width * 4};

    // The encoders write raw frame bytes; the interface keeps opaque byte
    // spans.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    auto *const dst8 = std::bit_cast<std::uint8_t *>(destination.data());

    const std::span<std::uint8_t> target{
        dst8, yuv420_layout_bytes(layout, semi_planar)};

    write_luma(target, source, plan);

    write_chroma(target.subspan(plan.row_stride * plan.slice_height), source,
                 plan);
}
} // namespace manotete::engine::video::video_detail
