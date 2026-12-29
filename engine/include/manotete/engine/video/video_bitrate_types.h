#ifndef MANO_ENGINE_VIDEO_VIDEO_BITRATE_TYPES_H
#define MANO_ENGINE_VIDEO_VIDEO_BITRATE_TYPES_H

/// The pixel dimensions and frame rate of one export, bundled because three
/// adjacent ints let the frame rate land in a dimension slot.
typedef struct mano_profile {
    int width;
    int height;
    int frame_rate;
} mano_profile_t;

#endif // MANO_ENGINE_VIDEO_VIDEO_BITRATE_TYPES_H
