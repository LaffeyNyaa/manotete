#ifndef MANO_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H
#define MANO_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H

#include "manotete/engine/video/codec_input_layout_types.h"

#if defined(__ANDROID__)

#include <media/NdkMediaCodec.h>

/// Reads the stride and slice height the encoder configured for its input
/// buffers; from Android 12 on a codec may read back padded rows, so writing
/// a tightly packed frame into the buffer can shift every row. The input
/// format query and the slice-height key both arrived in API 28, so each is
/// looked up at run time and the plain frame layout stands when either is
/// absent.
/// @param codec Configured encoder, or NULL for the plain frame layout.
/// @param frame Frame dimensions the codec was configured with.
/// @return The layout the codec expects, never smaller than `frame`.
mano_codec_input_layout_t
mano_codec_input_layout_query(AMediaCodec *codec,
                              mano_codec_frame_size_t frame);

#endif // defined(__ANDROID__)

#endif // MANO_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H
