#ifndef MANOTETE_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H
#define MANOTETE_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H

#include <media/NdkMediaCodec.h>

namespace manotete::engine::video {
/// Luma row stride and slice height the codec expects for its raw video
/// input; the frame dimensions stand in when the codec reports no layout.
struct codec_input_layout {
    int stride = 0;
    int slice_height = 0;
};

/// The frame dimensions one codec input is configured for; bundled because
/// two adjacent ints let width and height swap.
struct codec_frame_size {
    int width = 0;
    int height = 0;
};
} // namespace manotete::engine::video

#endif // MANOTETE_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H
