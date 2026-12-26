#include "manotete/engine/video/yuv420.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <new>

#include <libyuv/convert.h>
#include <libyuv/convert_from_argb.h>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::video::video_detail {
namespace {
/// A layout count measured in texels: a hostile negative reads as nothing,
/// because the unsigned cast would otherwise turn it into an enormous size.
std::size_t texel_count(int value) {
    return value > 0 ? static_cast<std::size_t>(value) : 0;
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

    // Subsampled chroma is rounded up, not down: a picture one texel wide or
    // tall still owns one partial chroma sample, and a zero height would
    // subtract one from an unsigned row count and report a size no buffer can
    // satisfy.
    const std::size_t chroma_width = (frame_width + 1) / 2;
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
    const std::size_t row_stride = texel_count(layout.stride);
    const std::size_t frame_width = texel_count(layout.width);
    const std::size_t frame_height = texel_count(layout.height);
    const std::size_t slice_height = texel_count(layout.slice_height);

    if (row_stride == 0 || frame_width == 0 || frame_height == 0) {
        return;
    }

    // libyuv reads and writes plain bytes; the interface keeps opaque spans.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    const auto *const source = std::bit_cast<const std::uint8_t *>(rgba.data());

    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    auto *const luma = std::bit_cast<std::uint8_t *>(destination.data());

    const core::byte_span chroma_region =
        destination.subspan(row_stride * slice_height);

    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    auto *const chroma = std::bit_cast<std::uint8_t *>(chroma_region.data());

    const int width = static_cast<int>(frame_width);
    const int height = static_cast<int>(frame_height);
    const int luma_stride = static_cast<int>(row_stride);

    const int chroma_stride =
        static_cast<int>(semi_planar ? row_stride : row_stride / 2);

    const int source_stride = width * 4;

    // Only planar I420 owns a second chroma plane; NV12 interleaves both into
    // the single region above, whose size never covers that farther offset.
    std::uint8_t *second_plane = nullptr;

    if (!semi_planar) {
        const core::byte_span second_region = chroma_region.subspan(
            static_cast<std::size_t>(chroma_stride) * (slice_height / 2));

        // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
        second_plane = std::bit_cast<std::uint8_t *>(second_region.data());
    }

    // libyuv names a byte order by the 32-bit word it reads, so "ABGR" is the
    // word 0xAABBGGRR, which is RGBA in memory here: the encoder's RGBA rows
    // take the ABGR entry points, never the RGBA one.
    int converted = 0;

    if (semi_planar) {
        converted = libyuv::ABGRToNV12(source, source_stride, luma, luma_stride,
                                       chroma, chroma_stride, width, height);
    } else {
        converted = libyuv::ABGRToI420(source, source_stride, luma, luma_stride,
                                       chroma, chroma_stride, second_plane,
                                       chroma_stride, width, height);
    }

    if (converted != 0) {
        throw std::bad_alloc{};
    }
}
} // namespace manotete::engine::video::video_detail
