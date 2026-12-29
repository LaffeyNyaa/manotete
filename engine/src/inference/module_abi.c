#include "manotete/engine/inference/module_abi.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/inference/module_abi_types.h"

static mano_log_level_t to_core_level(mano_log_level_t level) {
    switch (level) {
    case MANO_LOG_LEVEL_INFO:
        return MANO_LOG_LEVEL_INFO;
    case MANO_LOG_LEVEL_WARNING:
        return MANO_LOG_LEVEL_WARNING;
    case MANO_LOG_LEVEL_ERROR:
        break;
    }

    return MANO_LOG_LEVEL_ERROR;
}

void mano_module_abi_copy_term_text(char *destination, size_t capacity,
                                    const char *text, size_t size) {
    if (destination == NULL || capacity == 0U) {
        return;
    }

    const size_t text_size = text == NULL ? 0U : size;
    const size_t limit = capacity - 1U;
    const size_t length = text_size < limit ? text_size : limit;

    if (length > 0U) {
        memcpy(destination, text, length);
    }

    destination[length] = '\0';
}

mano_text_result_t mano_module_abi_locate(const char *relative) {
    mano_text_result_t result = {
        .status = MANO_ERR_INVALID,
        .text = NULL,
    };

    if (relative == NULL || relative[0] == '\0') {
        return result;
    }

    // The executable's directory is the only root the module is resolved
    // against, never the working directory.
    const char *base = SDL_GetBasePath();

    if (base == NULL) {
        result.status = MANO_ERR_NOT_FOUND;
        return result;
    }

    const size_t base_size = strlen(base);
    const size_t relative_size = strlen(relative);

    const bool needs_separator = base_size > 0U &&
                                 base[base_size - 1U] != '/' &&
                                 base[base_size - 1U] != '\\';

    if (base_size > SIZE_MAX - relative_size - 2U) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    const size_t capacity =
        base_size + relative_size + (needs_separator ? 2U : 1U);

    char *candidate = malloc(capacity);

    if (candidate == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    memcpy(candidate, base, base_size);
    size_t offset = base_size;

    if (needs_separator) {
        candidate[offset] = '/';
        ++offset;
    }

    memcpy(candidate + offset, relative, relative_size);
    offset += relative_size;
    candidate[offset] = '\0';

    // SDL owns the check: only a regular file counts, so a directory that
    // happens to carry the name never passes for the module or the model.
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(candidate, &info) || info.type != SDL_PATHTYPE_FILE) {
        free(candidate);
        result.status = MANO_ERR_NOT_FOUND;
        return result;
    }

    result.status = MANO_OK;
    result.text = candidate;
    return result;
}

static void log_no_args(mano_log_level_t severity, const char *key) {
    mano_log_message(severity, key);
}

static void log_one_signed(mano_log_level_t severity, const char *key,
                           int64_t value) {
    mano_log_message_args(severity, key, (long long)value);
}

static void log_one_text(mano_log_level_t severity, const char *key,
                         const char *text) {
    mano_log_message_args(severity, key, text == NULL ? "" : text);
}

static void log_three_signed(mano_log_level_t severity, const char *key,
                             int64_t first, int64_t second, int64_t third) {
    mano_log_message_args(severity, key, (long long)first, (long long)second,
                          (long long)third);
}

void mano_module_abi_forward_log(mano_log_level_t level, mano_log_stage_t stage,
                                 int64_t first, int64_t second, int64_t third,
                                 const char *text) {
    const mano_log_level_t severity = to_core_level(level);
    const char *key = mano_log_stage_key(stage);

    if (key == NULL) {
        return;
    }

    switch (stage) {
    case MANO_LOG_STAGE_GGUF_PARSED:
    case MANO_LOG_STAGE_TRANSLATION_LOADING:
        log_one_text(severity, key, text);
        break;
    case MANO_LOG_STAGE_TRANSLATION_GPU_ATTACHED:
    case MANO_LOG_STAGE_VRAM_BUDGET:
        log_one_signed(severity, key, first);
        break;
    case MANO_LOG_STAGE_ARENA_OVERFLOW:
        log_three_signed(severity, key, first, second, third);
        break;
    case MANO_LOG_STAGE_DEVICE_LOST:
        // Device loss always reports as an error, whatever the module sent.
        log_no_args(MANO_LOG_LEVEL_ERROR, key);
        break;
    case MANO_LOG_STAGE_MODEL_PATH_MISSING:
    case MANO_LOG_STAGE_TRANSLATION_WEIGHTS_LOADED:
    case MANO_LOG_STAGE_TRANSLATION_MODEL_READY:
    case MANO_LOG_STAGE_TRANSLATION_LOADING_CANCELLED:
    case MANO_LOG_STAGE_TRANSLATION_LOADING_FAILED:
    case MANO_LOG_STAGE_GPU_ATTACH_ERROR:
    case MANO_LOG_STAGE_TRANSLATION_CANCELLED:
    case MANO_LOG_STAGE_TRANSLATION_FAILED:
    case MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID:
    case MANO_LOG_STAGE_TRANSLATION_GPU_ATTACH_FAILED:
    case MANO_LOG_STAGE_GPU_DEVICE_CREATE_FAILED:
        log_no_args(severity, key);
        break;
    }
}

void mano_module_abi_log_trampoline(void *userdata, mano_log_level_t level,
                                    mano_log_stage_t stage, int64_t first,
                                    int64_t second, int64_t third,
                                    const char *text) {
    (void)userdata;

    mano_module_abi_forward_log(level, stage, first, second, third,
                                text == NULL ? "" : text);
}

bool mano_module_abi_cancel_trampoline(void *userdata) {
    const mano_cancel_gate_t *gate = (const mano_cancel_gate_t *)userdata;

    if (gate == NULL || gate->cancelled == NULL) {
        return false;
    }

    return gate->cancelled(gate->user);
}
