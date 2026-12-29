#ifndef MANO_INFERENCE_API_TYPES_H
#define MANO_INFERENCE_API_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/// The session the module hands out. The module owns the definition; a caller
/// only ever passes the pointer back to it.
struct mano_inference;

/// A phrase and the wording the game prefers instead of it. Both arrays are
/// NUL-terminated C strings: the layout is pinned for the C ABI, so a reader
/// takes their length from the terminator and never from a stored count.
typedef struct mano_term {
    char source[256];
    char target[256];
} mano_term_t;

/// How much a diagnostic record matters to the player.
typedef enum mano_log_level {
    MANO_LOG_LEVEL_INFO = 0,
    MANO_LOG_LEVEL_WARNING,
    MANO_LOG_LEVEL_ERROR
} mano_log_level_t;

/// Identifies the record; the game maps it to the localized sentence it
/// prints, together with the values and the text the record carries. The
/// numeric values are part of the C ABI, so an appended stage keeps every
/// earlier code's meaning.
typedef enum mano_log_stage {
    MANO_LOG_STAGE_MODEL_PATH_MISSING = 0,
    MANO_LOG_STAGE_GGUF_PARSED,
    MANO_LOG_STAGE_TRANSLATION_LOADING,
    MANO_LOG_STAGE_TRANSLATION_WEIGHTS_LOADED,
    MANO_LOG_STAGE_TRANSLATION_GPU_ATTACHED,
    MANO_LOG_STAGE_TRANSLATION_MODEL_READY,
    MANO_LOG_STAGE_TRANSLATION_LOADING_CANCELLED,
    MANO_LOG_STAGE_TRANSLATION_LOADING_FAILED,
    MANO_LOG_STAGE_VRAM_BUDGET,
    MANO_LOG_STAGE_GPU_ATTACH_ERROR,
    MANO_LOG_STAGE_TRANSLATION_CANCELLED,
    MANO_LOG_STAGE_TRANSLATION_FAILED,
    MANO_LOG_STAGE_ARENA_OVERFLOW,
    MANO_LOG_STAGE_DEVICE_LOST,
    MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID,
    MANO_LOG_STAGE_TRANSLATION_GPU_ATTACH_FAILED,
    MANO_LOG_STAGE_GPU_DEVICE_CREATE_FAILED
} mano_log_stage_t;

/// Sink that receives one diagnostic record at a time. `stage` chooses the
/// sentence the game prints; only the fields that sentence needs are filled.
/// `text` carries a path or a model part name, never a sentence, and is NULL
/// when unused.
typedef void (*mano_log_callback_t)(void *userdata, mano_log_level_t level,
                                    mano_log_stage_t stage, int64_t first,
                                    int64_t second, int64_t third,
                                    const char *text);

/// Polled while the module works; returning true abandons the call. `userdata`
/// is the value the caller installed with the call.
typedef bool (*mano_cancelled_fn_t)(void *userdata);

#endif // MANO_INFERENCE_API_TYPES_H
