#include "manotete/engine/inference/log_forward.h"

#include "locales_embedded.h"

const char *mano_log_stage_key(mano_log_stage_t stage) {
    switch (stage) {
    case MANO_LOG_STAGE_MODEL_PATH_MISSING:
        return mano_i18n_embedded_key_logInferenceModelPathMissing;
    case MANO_LOG_STAGE_GGUF_PARSED:
        return mano_i18n_embedded_key_logInferenceGgufParsed;
    case MANO_LOG_STAGE_TRANSLATION_LOADING:
        return mano_i18n_embedded_key_logInferenceTranslationLoading;
    case MANO_LOG_STAGE_TRANSLATION_WEIGHTS_LOADED:
        return mano_i18n_embedded_key_logInferenceTranslationWeightsLoaded;
    case MANO_LOG_STAGE_TRANSLATION_GPU_ATTACHED:
        return mano_i18n_embedded_key_logInferenceTranslationGpuAttached;
    case MANO_LOG_STAGE_TRANSLATION_MODEL_READY:
        return mano_i18n_embedded_key_logInferenceTranslationModelReady;
    case MANO_LOG_STAGE_TRANSLATION_LOADING_CANCELLED:
        return mano_i18n_embedded_key_logInferenceTranslationLoadingCancelled;
    case MANO_LOG_STAGE_TRANSLATION_LOADING_FAILED:
        return mano_i18n_embedded_key_logInferenceTranslationLoadingFailed;
    case MANO_LOG_STAGE_VRAM_BUDGET:
        return mano_i18n_embedded_key_logInferenceVramBudget;
    case MANO_LOG_STAGE_GPU_ATTACH_ERROR:
        return mano_i18n_embedded_key_logInferenceGpuAttachError;
    case MANO_LOG_STAGE_TRANSLATION_CANCELLED:
        return mano_i18n_embedded_key_logInferenceTranslationCancelled;
    case MANO_LOG_STAGE_TRANSLATION_FAILED:
        return mano_i18n_embedded_key_logInferenceTranslationFailed;
    case MANO_LOG_STAGE_ARENA_OVERFLOW:
        return mano_i18n_embedded_key_logInferenceArenaOverflow;
    case MANO_LOG_STAGE_DEVICE_LOST:
        return mano_i18n_embedded_key_logInferenceDeviceLost;
    case MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID:
        return mano_i18n_embedded_key_logInferenceTranslationRequestInvalid;
    case MANO_LOG_STAGE_TRANSLATION_GPU_ATTACH_FAILED:
        return mano_i18n_embedded_key_logInferenceTranslationGpuAttachFailed;
    case MANO_LOG_STAGE_GPU_DEVICE_CREATE_FAILED:
        return mano_i18n_embedded_key_logInferenceGpuDeviceCreateFailed;
    }

    return NULL;
}
