#ifndef MANO_ENGINE_VIDEO_ENCODER_TYPES_H
#define MANO_ENGINE_VIDEO_ENCODER_TYPES_H

/// Why the last call failed; the game maps this to localized text. The first
/// failure is latched, so a later call never rewrites it. The type carries the
/// `failure` suffix because C shares one namespace between type names and
/// function names, and `mano_encoder_error` names the
/// accessor that reads it.
typedef enum mano_encoder_failure {
    MANO_ENCODER_FAILURE_NONE = 0,
    MANO_ENCODER_FAILURE_UNSUPPORTED,
    MANO_ENCODER_FAILURE_OPEN_FAILED,
    MANO_ENCODER_FAILURE_VIDEO_FAILED,
    MANO_ENCODER_FAILURE_AUDIO_FAILED,
    MANO_ENCODER_FAILURE_FINISH_FAILED
} mano_encoder_failure_t;

/// What one export writes: where the MP4 lands and the frame geometry the
/// platform encoder configures. `path` is either a filesystem path or an
/// Android content URI; it is UTF-8, NUL-terminated and borrowed, because the
/// caller keeps it alive for the duration of `open` only and the encoder
/// copies what it needs after.
typedef struct mano_encoder_config {
    const char *path;
    int width;
    int height;
    int frame_rate;
} mano_encoder_config_t;

#endif // MANO_ENGINE_VIDEO_ENCODER_TYPES_H
