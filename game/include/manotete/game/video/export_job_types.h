#ifndef MANO_GAME_VIDEO_EXPORT_JOB_TYPES_H
#define MANO_GAME_VIDEO_EXPORT_JOB_TYPES_H

#include <stdbool.h>
#include <stddef.h>

/// Why an export stopped; the editor maps this to localized text.
typedef enum mano_video_export_error {
    MANO_VIDEO_EXPORT_ERROR_NONE = 0,
    MANO_VIDEO_EXPORT_ERROR_EMPTY,
    MANO_VIDEO_EXPORT_ERROR_ENCODER_UNAVAILABLE,
    MANO_VIDEO_EXPORT_ERROR_AUDIO_FAILED,
    MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED,
} mano_video_export_error_t;

typedef enum mano_video_export_phase {
    MANO_VIDEO_EXPORT_PHASE_IDLE = 0,
    MANO_VIDEO_EXPORT_PHASE_PREPARING,
    MANO_VIDEO_EXPORT_PHASE_RENDERING,
    MANO_VIDEO_EXPORT_PHASE_FINISHING,
    MANO_VIDEO_EXPORT_PHASE_DONE,
    MANO_VIDEO_EXPORT_PHASE_FAILED,
    MANO_VIDEO_EXPORT_PHASE_CANCELLED,
} mano_video_export_phase_t;

/// Output destination, dimensions and frame rate chosen by the user. `path` is
/// either a filesystem path or an Android content URI, owned for the call.
typedef struct mano_video_export_settings {
    char *path;
    int width;
    int height;
    int frame_rate;
} mano_video_export_settings_t;

/// Which teardown actions an export step should take.
typedef struct mano_video_teardown_steps {
    bool end_preview;
    bool wait_audio;
    bool cancel_encoder;
    bool reset_encoder;
} mano_video_teardown_steps_t;

#endif // MANO_GAME_VIDEO_EXPORT_JOB_TYPES_H
