#pragma once

#include <cstddef>
#include <cstdint>

namespace manotete::engine::video::video_detail {

/** Alignment codecs commonly request for raw luma row strides and slice
 * heights. */
inline constexpr int yuv420_alignment = 32;

/** Byte size of a tightly packed 8-bit 4:2:0 frame; NV12 and I420 store the
 * same amount. */
std::size_t yuv420_frame_bytes(int width, int height);

/** Rounds a frame dimension up to the stride/slice-height alignment encoders
 * expect. */
int yuv420_aligned_dimension(int value);

/** Bytes needed for one raw frame stored with the codec's own luma row stride
    and slice height: the chroma planes start at `stride * slice_height`, NV12
    steps its interleaved rows by `stride`, and I420 steps half-stride planes.
  */
std::size_t yuv420_layout_bytes(int width, int height, int stride,
                                int slice_height, bool semi_planar);

/** Converts tightly packed top-left RGBA8 rows into an 8-bit 4:2:0 frame in
    the BT.601 limited range the platform encoders expect. The destination
    steps luma rows by `stride`, starts chroma at `stride * slice_height`, and
    leaves any alignment padding untouched; `semi_planar` selects NV12
    (interleaved U then V) instead of I420. */
void convert_rgba_to_yuv420(std::uint8_t *destination, const std::uint8_t *rgba,
                            int width, int height, int stride, int slice_height,
                            bool semi_planar);

} // namespace manotete::engine::video::video_detail
