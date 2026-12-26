#ifndef MANOTETE_ENGINE_VIDEO_YUV420_H
#define MANOTETE_ENGINE_VIDEO_YUV420_H

#include <cstddef>
#include <cstdint>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::video::video_detail {
/// Alignment codecs commonly request for raw luma row strides and slice
/// heights.
inline constexpr int yuv420_alignment = 32;

/// The geometry a codec lays a picture out with: the displayed size plus the
/// luma row stride and slice height the buffer was configured with. Bundled
/// because these four ints describe one layout, not four free choices.
struct yuv420_layout {
    int width = 0;
    int height = 0;
    int stride = 0;
    int slice_height = 0;
};

/// Byte size of a tightly packed 8-bit 4:2:0 frame; NV12 and I420 store the
/// same amount. A dimension that is not positive contributes nothing.
std::size_t yuv420_frame_bytes(int width, int height);

/// Rounds a frame dimension up to the stride/slice-height alignment encoders
/// expect.
/// @param value Frame dimension to round up.
/// @return Dimension aligned for encoder strides and slice heights.
int yuv420_aligned_dimension(int value);

/// Bytes needed for one raw frame stored with the layout's own luma row stride
/// and slice height: the chroma planes start at `stride * slice_height`, NV12
/// steps its interleaved rows by `stride`, and I420 steps half-stride planes.
/// The chroma plane is rounded up to whole rows and whole samples, so the
/// answer stays a size a caller can actually allocate even for a layout too
/// short or too narrow to subsample; a negative count reads as zero rather
/// than wrapping through the cast.
std::size_t yuv420_layout_bytes(const yuv420_layout &layout, bool semi_planar);

/// Converts tightly packed top-left RGBA8 rows into an 8-bit 4:2:0 frame in
/// the BT.601 limited range the platform encoders expect. The destination
/// follows `layout`: luma rows step by its stride, chroma starts at
/// `stride * slice_height`, and any alignment padding stays untouched;
/// `semi_planar` selects NV12 (interleaved U then V) instead of I420.
/// @param destination Buffer at least `yuv420_layout_bytes(layout,
/// semi_planar)` bytes long.
/// @param rgba Tightly packed RGBA8 rows, `width * height` pixels.
/// @param layout Frame size together with the stride and slice height the
/// codec configured.
/// @param semi_planar Whether to write NV12 instead of I420.
/// @throws std::bad_alloc When libyuv cannot allocate the temporary chroma row
/// its semi-planar interleave needs.
void convert_rgba_to_yuv420(core::byte_span destination,
                            core::const_byte_span rgba,
                            const yuv420_layout &layout, bool semi_planar);
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_YUV420_H
