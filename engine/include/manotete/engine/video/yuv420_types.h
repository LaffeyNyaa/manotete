#ifndef MANO_ENGINE_VIDEO_YUV420_TYPES_H
#define MANO_ENGINE_VIDEO_YUV420_TYPES_H

/// The geometry a codec lays a picture out with: the displayed size plus the
/// luma row stride and slice height the buffer was configured with. Bundled
/// because these four ints describe one layout, not four free choices.
typedef struct mano_yuv420_layout {
    int width;
    int height;
    int stride;
    int slice_height;
} mano_yuv420_layout_t;

#endif // MANO_ENGINE_VIDEO_YUV420_TYPES_H
