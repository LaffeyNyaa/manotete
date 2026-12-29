#ifndef MANO_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_TYPES_H
#define MANO_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_TYPES_H

/// Luma row stride and slice height a codec expects for its raw video input.
/// The frame dimensions stand in when the codec reports no layout of its own.
typedef struct mano_codec_input_layout {
    int stride;
    int slice_height;
} mano_codec_input_layout_t;

/// The frame dimensions one codec input is configured for; bundled because two
/// adjacent ints let width and height swap silently.
typedef struct mano_codec_frame_size {
    int width;
    int height;
} mano_codec_frame_size_t;

#endif // MANO_ENGINE_VIDEO_CODEC_INPUT_LAYOUT_TYPES_H
