#include "manotete/inference/session.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/gpu/vram.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/gpu_attach.h"
#include "manotete/inference/translate/translator.h"

struct mano_inference {
    mano_device_t *device;
    mano_translator_t *translation;
    mano_text_tokenizer_t *translation_tokenizer;
    mano_translator_t *pending_model;
    mano_text_tokenizer_t *pending_vocab;
    size_t vram_budget;
    bool gpu_lost_reported;
};

struct mano_inference *mano_inference_create(void) {
    return calloc(1U, sizeof(struct mano_inference));
}

void mano_inference_destroy(struct mano_inference *inference) {
    if (inference == NULL) {
        return;
    }

    // The device is declared first and released last, so every model buffer
    // can be returned to it during teardown.
    mano_text_tokenizer_destroy(inference->translation_tokenizer);
    mano_translator_destroy(inference->translation);
    mano_text_tokenizer_destroy(inference->pending_vocab);
    mano_translator_destroy(inference->pending_model);
    mano_device_destroy(inference->device);
    free(inference);
}

bool mano_inference_device_lost(struct mano_inference *inference) {
    if (inference == NULL || inference->device == NULL ||
        !mano_device_lost(inference->device)) {
        return false;
    }

    if (!inference->gpu_lost_reported) {
        inference->gpu_lost_reported = true;

        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                             MANO_LOG_STAGE_DEVICE_LOST);
    }

    return true;
}

size_t mano_inference_prepare_device(struct mano_inference *inference,
                                     int32_t gpu_layers) {
    if (inference == NULL) {
        return 0U;
    }

    mano_vram_t usage = {0U, 0U};
    const bool probed = mano_vram_probe(&usage);

    if (gpu_layers != 0 && inference->device == NULL) {
        inference->device = mano_device_create();

        if (inference->device == NULL) {
            mano_log_sink_record(mano_log_sink_instance(),
                                 MANO_LOG_LEVEL_WARNING,
                                 MANO_LOG_STAGE_GPU_DEVICE_CREATE_FAILED);
        }
    }

    size_t budget = probed ? mano_vram_usable(usage) : 0U;

    if (!probed && inference->device != NULL) {
        const size_t total = mano_device_adapter_total_bytes(inference->device);

        budget = total > MANO_VRAM_RESERVE_BYTES
                     ? total - MANO_VRAM_RESERVE_BYTES
                     : 0U;
    }

    mano_log_sink_record_values(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                                MANO_LOG_STAGE_VRAM_BUDGET, (int64_t)budget, 0,
                                0);

    inference->vram_budget = budget;
    return budget;
}

uint32_t mano_inference_translation_plan(struct mano_inference *inference,
                                         const mano_translator_t *model) {
    if (inference == NULL || model == NULL) {
        return 0U;
    }

    const size_t fixed = mano_translator_gpu_fixed_bytes(model);

    const size_t used = inference->device != NULL
                            ? mano_device_allocated_bytes(inference->device)
                            : 0U;

    const size_t available =
        inference->vram_budget > used ? inference->vram_budget - used : 0U;

    const size_t reserve = fixed <= SIZE_MAX - MANO_TRANSLATION_COMPUTE_BYTES
                               ? fixed + MANO_TRANSLATION_COMPUTE_BYTES
                               : SIZE_MAX;

    if (available <= reserve) {
        return 0U;
    }

    return (uint32_t)mano_translator_gpu_plan_layers(model, available - reserve,
                                                     NULL);
}

static bool load_cancelled(void) {
    return mano_cancel_registry_cancelled(mano_cancel_registry_instance());
}

mano_status_t
mano_inference_load_translation_weights(struct mano_inference *inference,
                                        const char *path) {
    if (inference == NULL || path == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_log_sink_record_text(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                              MANO_LOG_STAGE_TRANSLATION_LOADING, path,
                              strlen(path));

    mano_translator_destroy(inference->pending_model);
    mano_text_tokenizer_destroy(inference->pending_vocab);
    inference->pending_model = NULL;
    inference->pending_vocab = NULL;

    if (load_cancelled()) {
        return MANO_ERR_CANCELLED;
    }

    inference->pending_model = mano_translator_create(path);

    if (inference->pending_model == NULL) {
        return MANO_ERR_STATE;
    }

    if (load_cancelled()) {
        return MANO_ERR_CANCELLED;
    }

    inference->pending_vocab = mano_text_tokenizer_create(path);

    if (inference->pending_vocab == NULL) {
        return MANO_ERR_STATE;
    }

    if (load_cancelled()) {
        return MANO_ERR_CANCELLED;
    }

    mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                         MANO_LOG_STAGE_TRANSLATION_WEIGHTS_LOADED);

    return MANO_OK;
}

mano_status_t
mano_inference_attach_translation(struct mano_inference *inference,
                                  int32_t gpu_layers) {
    if (inference == NULL || inference->pending_model == NULL) {
        return MANO_ERR_STATE;
    }

    if (gpu_layers != 0 && inference->device != NULL &&
        inference->vram_budget != 0U) {
        uint32_t resident = 0U;

        const uint32_t plan = mano_inference_translation_plan(
            inference, inference->pending_model);

        // The device must outlive the buffers the model attaches.
        mano_translator_gpu_bind_device(inference->pending_model,
                                        inference->device);

        const mano_status_t status = mano_translator_gpu_attach(
            inference->pending_model, plan, &resident);

        if (status == MANO_ERR_CANCELLED) {
            return MANO_ERR_CANCELLED;
        }

        if (status != MANO_OK || resident == 0U) {
            mano_log_sink_record(mano_log_sink_instance(),
                                 MANO_LOG_LEVEL_WARNING,
                                 MANO_LOG_STAGE_TRANSLATION_GPU_ATTACH_FAILED);
        } else {
            mano_log_sink_record_values(mano_log_sink_instance(),
                                        MANO_LOG_LEVEL_INFO,
                                        MANO_LOG_STAGE_TRANSLATION_GPU_ATTACHED,
                                        (int64_t)resident, 0, 0);
        }

        if (load_cancelled()) {
            return MANO_ERR_CANCELLED;
        }
    }

    inference->translation = inference->pending_model;
    inference->translation_tokenizer = inference->pending_vocab;
    inference->pending_model = NULL;
    inference->pending_vocab = NULL;
    return MANO_OK;
}

mano_status_t
mano_inference_finish_translation_load(struct mano_inference *inference) {
    if (load_cancelled()) {
        return MANO_ERR_CANCELLED;
    }

    if (inference != NULL) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                             MANO_LOG_STAGE_TRANSLATION_MODEL_READY);
    }

    return MANO_OK;
}

void mano_inference_unload_translation(struct mano_inference *inference) {
    if (inference == NULL) {
        return;
    }

    // Releasing the vocabulary first keeps a later translator failure from
    // leaving its tables alive for the rest of the session.
    mano_text_tokenizer_destroy(inference->translation_tokenizer);
    mano_translator_destroy(inference->translation);
    inference->translation_tokenizer = NULL;
    inference->translation = NULL;
}

bool mano_inference_has_translation(struct mano_inference *inference) {
    return inference != NULL && inference->translation != NULL;
}

bool mano_inference_has_translation_tokenizer(
    struct mano_inference *inference) {
    return inference != NULL && inference->translation_tokenizer != NULL;
}

mano_translator_t *
mano_inference_translation(struct mano_inference *inference) {
    return inference != NULL ? inference->translation : NULL;
}

mano_text_tokenizer_t *
mano_inference_translation_tokenizer(struct mano_inference *inference) {
    return inference != NULL ? inference->translation_tokenizer : NULL;
}
