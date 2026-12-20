#include "manotete/engine/video/codec_input_layout.h"

#include <cstdint>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

namespace manotete::engine::video::video_detail {
codec_input_layout query_codec_input_layout(AMediaCodec *codec,
                                            const codec_frame_size &frame) {
    const int width = frame.width;
    const int height = frame.height;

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
