#ifndef MANO_ENGINE_VIDEO_MF_MEDIA_TYPE_TYPES_H
#define MANO_ENGINE_VIDEO_MF_MEDIA_TYPE_TYPES_H

/// Frame geometry and rate an encoder negotiates into a media type.
typedef struct mano_mf_video_mode {
    int width;
    int height;
    int frame_rate;
} mano_mf_video_mode_t;

#endif // MANO_ENGINE_VIDEO_MF_MEDIA_TYPE_TYPES_H
