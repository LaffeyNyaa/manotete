#ifndef MANOTETE_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H
#define MANOTETE_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H

#include <media/NdkMediaCodec.h>

namespace manotete::engine::video::video_detail {
/** Luma row stride and slice height the codec expects for its raw video
    input; the frame dimensions stand in when the codec reports no layout. */
struct codec_input_layout {
    int stride = 0;
    int slice_height = 0;
};

/** Reads the stride and slice height the encoder configured for its input
    buffers; from Android 12 on a codec may read back padded rows, so writing
    a tightly packed frame into the buffer can shift every row. */
codec_input_layout query_codec_input_layout(AMediaCodec *codec, int width,
                                            int height);
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_H
