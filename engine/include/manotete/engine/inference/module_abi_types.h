#ifndef MANO_ENGINE_INFERENCE_MODULE_ABI_TYPES_H
#define MANO_ENGINE_INFERENCE_MODULE_ABI_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/engine/core/log_types.h"

#if defined(_WIN32)

/// File name of the shared inference library, resolved next to the executable.
#define MANO_INFERENCE_MODULE_NAME "mano_inference.dll"

#else

/// File name of the shared inference library, resolved next to the executable.
#define MANO_INFERENCE_MODULE_NAME "libmano_inference.so"

#endif

/// The translation model the module opens, relative to the executable.
#define MANO_INFERENCE_TRANSLATION_MODEL "models/Hy-MT2-1.8B-Q4_K_M.gguf"

/// How many layers the module offloads: every one it can fit.
#define MANO_INFERENCE_GPU_LAYERS (-1)

/// The session type of the shared inference module. The engine never defines
/// it and only passes the module's pointer back to the module.
struct mano_inference;

/// Stage of one diagnostic record; the engine maps it to the localized
/// sentence it prints. The numeric values are the module's C ABI, so appended
/// stages keep every earlier code's meaning.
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
    MANO_LOG_STAGE_GPU_DEVICE_CREATE_FAILED,
} mano_log_stage_t;

/// One glossary entry in the module's C ABI; the fixed arrays keep the struct
/// free of allocation so it crosses the library boundary unchanged. Both
/// arrays are NUL-terminated C strings.
typedef struct mano_term {
    char source[256];
    char target[256];
} mano_term_t;

/// Polled while the module works; returning true cancels the call. The module
/// receives it with a pointer to the call's `mano_cancel_gate_t`
/// as `user`; the engine receives it with the caller's context.
typedef bool (*mano_cancelled_fn_t)(void *user);

/// Sink that receives one diagnostic record at a time. `stage` chooses the
/// sentence the engine prints; only the fields that sentence needs are filled.
/// `text` carries a path or a model part name, never a sentence, and is NULL
/// when unused.
typedef void (*mano_log_callback_t)(void *userdata, mano_log_level_t level,
                                    mano_log_stage_t stage, int64_t first,
                                    int64_t second, int64_t third,
                                    const char *text);

/// Adapter between the engine's cancellation probe and the module's callback:
/// it lives on the caller's stack for the duration of the module call, because
/// the module only polls it while that call runs.
typedef struct mano_cancel_gate {
    mano_cancelled_fn_t cancelled;
    void *user;
} mano_cancel_gate_t;

_Static_assert(sizeof(mano_term_t) == 512U,
               "the term blob layout is part of the module C ABI");

_Static_assert(sizeof(mano_log_level_t) == 4U,
               "the log level layout is part of the module C ABI");

_Static_assert(sizeof(mano_log_stage_t) == 4U,
               "the log stage layout is part of the module C ABI");

#endif // MANO_ENGINE_INFERENCE_MODULE_ABI_TYPES_H
