#ifndef MANO_GAME_VIDEO_ENCODER_WORKER_TYPES_H
#define MANO_GAME_VIDEO_ENCODER_WORKER_TYPES_H

#include <stdint.h>

/// Destination and the interleaved 48 kHz stereo PCM the mixer produced. Text
/// members are NUL-terminated and borrowed for the call only.
typedef struct mano_video_encode_settings {
    const char *path;
    const char *pcm_path;
    int width;
    int height;
    int frame_rate;
} mano_video_encode_settings_t;

#endif // MANO_GAME_VIDEO_ENCODER_WORKER_TYPES_H
