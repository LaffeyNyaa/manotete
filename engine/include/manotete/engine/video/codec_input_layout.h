#pragma once

#include <cstdint>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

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
inline codec_input_layout query_codec_input_layout(AMediaCodec *codec,
                                                   int width, int height) {
    codec_input_layout layout{width, height};

    AMediaFormat *format =
        codec != nullptr ? AMediaCodec_getInputFormat(codec) : nullptr;

    if (format == nullptr) {
        return layout;
    }

    std::int32_t stride = 0;
    std::int32_t slice_height = 0;

    if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_STRIDE, &stride) &&
        stride >= width && (stride % 2) == 0) {
        layout.stride = stride;
    }

    if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SLICE_HEIGHT,
                              &slice_height) &&
        slice_height >= height && (slice_height % 2) == 0) {
        layout.slice_height = slice_height;
    }

    AMediaFormat_delete(format);

    return layout;
}

} // namespace manotete::engine::video::video_detail
