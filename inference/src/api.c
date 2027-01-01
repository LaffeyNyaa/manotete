#include "manotete/inference/api.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/session.h"

static bool load_cancelled(void) {
    return mano_cancel_registry_cancelled(mano_cancel_registry_instance());
}

static mano_status_t load_translation_steps(struct mano_inference *inference,
                                            const char *model_path,
                                            int32_t gpu_layers, bool prepare) {
    mano_status_t status =
        mano_inference_load_translation_weights(inference, model_path);

    if (status != MANO_OK) {
        return status;
    }

    if (prepare) {
        mano_inference_prepare_device(inference, gpu_layers);

        if (load_cancelled()) {
            return MANO_ERR_CANCELLED;
        }
    }

    status = mano_inference_attach_translation(inference, gpu_layers);

    if (status != MANO_OK) {
        return status;
    }

    status = mano_inference_finish_translation_load(inference);

    // A lower layer may report an I/O or state error when the load was
    // abandoned, so the installed probe has the final word.
    if (status != MANO_OK && load_cancelled()) {
        return MANO_ERR_CANCELLED;
    }

    return status;
}

static void report_load_failure(mano_status_t status) {
    if (status == MANO_ERR_CANCELLED) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                             MANO_LOG_STAGE_TRANSLATION_LOADING_CANCELLED);
    } else {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                             MANO_LOG_STAGE_TRANSLATION_LOADING_FAILED);
    }
}

MANO_API void mano_set_log(mano_log_callback_t callback, void *userdata) {
    mano_log_sink_install(mano_log_sink_instance(), callback, userdata);
}

MANO_API void mano_destroy(struct mano_inference *inference) {
    mano_inference_destroy(inference);
}

// The dll hands malloc-ed buffers out through its C ABI, so this entry
// releases them across the module boundary.
MANO_API void mano_free(void *memory) { free(memory); }

MANO_API struct mano_inference *
mano_create_translation(const char *model_path, int32_t gpu_layers,
                        mano_cancelled_fn_t cancelled,
                        void *cancelled_userdata) {
    mano_cancel_registry_t *registry = mano_cancel_registry_instance();
    mano_cancel_registry_install(registry, cancelled, cancelled_userdata);

    struct mano_inference *inference = NULL;

    if (model_path == NULL) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                             MANO_LOG_STAGE_MODEL_PATH_MISSING);
    } else {
        inference = mano_inference_create();

        if (inference != NULL) {
            const mano_status_t status =
                load_translation_steps(inference, model_path, gpu_layers, true);

            if (status != MANO_OK) {
                report_load_failure(status);
                mano_inference_destroy(inference);
                inference = NULL;
            }
        } else {
            report_load_failure(MANO_ERR_ALLOC);
        }
    }

    mano_cancel_registry_install(registry, NULL, NULL);
    return inference;
}

MANO_API mano_status_t mano_load_translation(struct mano_inference *inference,
                                             const char *model_path,
                                             int32_t gpu_layers,
                                             mano_cancelled_fn_t cancelled,
                                             void *cancelled_userdata) {
    mano_cancel_registry_t *registry = mano_cancel_registry_instance();
    mano_cancel_registry_install(registry, cancelled, cancelled_userdata);

    mano_status_t status = MANO_OK;

    if (inference == NULL || model_path == NULL) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                             MANO_LOG_STAGE_MODEL_PATH_MISSING);
        status = MANO_ERR_INVALID;
    } else if (mano_inference_has_translation(inference)) {
        status = MANO_OK;
    } else {
        status =
            load_translation_steps(inference, model_path, gpu_layers, false);

        if (status != MANO_OK) {
            report_load_failure(status);
        }
    }

    mano_cancel_registry_install(registry, NULL, NULL);
    return status;
}

MANO_API void mano_unload_translation(struct mano_inference *inference) {
    mano_inference_unload_translation(inference);
}
