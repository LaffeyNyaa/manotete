#include "manotete/engine/video/codec_input_layout.h"

#include <bit>
#include <cstdint>

#include <dlfcn.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include "manotete/engine/video/android_encoder.h"

namespace manotete::engine::video {
codec_input_layout
android_encoder::query_codec_input_layout(AMediaCodec *codec,
                                          const codec_frame_size &frame) {
    const int width = frame.width;
    const int height = frame.height;

    codec_input_layout layout{.stride = width, .slice_height = height};

    // Android 28 introduced both the input-format query and the slice-height
    // key: a direct reference would make the loader reject this library on
    // the older systems the game's minimum supports, so both resolve at
    // runtime and the plain frame layout stands when either is absent.
    using input_format_query = AMediaFormat *(*)(AMediaCodec *);

    const auto get_input_format = std::bit_cast<input_format_query>(
        dlsym(RTLD_DEFAULT, "AMediaCodec_getInputFormat"));

    AMediaFormat *format = codec != nullptr && get_input_format != nullptr
                               ? get_input_format(codec)
                               : nullptr;

    if (format == nullptr) {
        return layout;
    }

    std::int32_t stride = 0;
    std::int32_t slice_height = 0;

    if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_STRIDE, &stride) &&
        stride >= width && (stride % 2) == 0) {
        layout.stride = stride;
    }

    const auto *const slice_height_key = static_cast<const char *>(
        dlsym(RTLD_DEFAULT, "AMEDIAFORMAT_KEY_SLICE_HEIGHT"));

    if (slice_height_key != nullptr &&
        AMediaFormat_getInt32(format, slice_height_key, &slice_height) &&
        slice_height >= height && (slice_height % 2) == 0) {
        layout.slice_height = slice_height;
    }

    AMediaFormat_delete(format);

    return layout;
}
} // namespace manotete::engine::video
