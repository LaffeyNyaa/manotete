#ifndef MANO_ENGINE_VIDEO_YUV420_H
#define MANO_ENGINE_VIDEO_YUV420_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/video/yuv420_types.h"

/// Alignment codecs commonly request for raw luma row strides and slice
/// heights.
enum { MANO_YUV420_ALIGNMENT = 32 };

/// @return Byte size of a tightly packed 8-bit 4:2:0 frame, which NV12 and
/// I420 share; a dimension that is not positive contributes nothing.
size_t mano_yuv420_frame_bytes(int width, int height);

/// Rounds a frame dimension up to the stride and slice-height alignment
/// encoders expect.
/// @param value Frame dimension to round up.
/// @return The aligned dimension; a value below one still yields an aligned
/// block, so callers clamp the result themselves.
int mano_yuv420_aligned_dimension(int value);

/// Bytes needed for one raw frame stored with the layout's own luma row stride
/// and slice height: the chroma planes start at `stride * slice_height`, NV12
/// steps its interleaved rows by `stride`, and I420 steps half-stride planes.
/// The chroma region is rounded up to whole rows and whole samples, so the
/// answer stays a size a caller can actually allocate even for a layout too
/// short or too narrow to subsample; a negative count reads as zero rather
/// than wrapping through the cast.
/// @param layout Frame size together with the stride and slice height the
/// codec configured.
/// @param semi_planar Whether the frame is NV12 instead of I420.
size_t mano_yuv420_layout_bytes(mano_yuv420_layout_t layout, bool semi_planar);

/// Converts tightly packed top-left RGBA8 rows into an 8-bit 4:2:0 frame in
/// the BT.601 limited range the platform encoders expect, with the 2x2 box
/// filter libyuv's `ABGRToI420`/`ABGRToNV12` applied to each chroma sample.
/// The destination follows `layout`: luma rows step by its stride, chroma
/// starts at `stride * slice_height`, and alignment padding stays untouched.
/// Nothing is written when either buffer is too small for the frame, which
/// keeps a misreported codec layout from reading or writing out of bounds.
/// @param destination Buffer at least
/// `mano_yuv420_layout_bytes(layout, semi_planar)` bytes long.
/// @param destination_size Byte count of `destination`.
/// @param rgba Tightly packed RGBA8 rows, `width * height` pixels.
/// @param rgba_size Byte count of `rgba`.
/// @param layout Frame size together with the stride and slice height the
/// codec configured.
/// @param semi_planar Whether to write NV12 (U then V interleaved) instead of
/// I420.
void mano_yuv420_convert(uint8_t *destination, size_t destination_size,
                         const uint8_t *rgba, size_t rgba_size,
                         mano_yuv420_layout_t layout, bool semi_planar);

#endif // MANO_ENGINE_VIDEO_YUV420_H
