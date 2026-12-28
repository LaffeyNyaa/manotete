#include "manotete/engine/inference/log_forward.h"

#include <string_view>

#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::inference {
std::string_view log_stage_key(manotete_log_stage stage) {
    switch (stage) {
    case manotete_log_stage::ModelPathMissing:
        return i18n::key::logInferenceModelPathMissing;
    case manotete_log_stage::GgufParsed:
        return i18n::key::logInferenceGgufParsed;
    case manotete_log_stage::TranslationLoading:
        return i18n::key::logInferenceTranslationLoading;
    case manotete_log_stage::TranslationWeightsLoaded:
        return i18n::key::logInferenceTranslationWeightsLoaded;
    case manotete_log_stage::TranslationGpuAttached:
        return i18n::key::logInferenceTranslationGpuAttached;
    case manotete_log_stage::TranslationModelReady:
        return i18n::key::logInferenceTranslationModelReady;
    case manotete_log_stage::TranslationLoadingCancelled:
        return i18n::key::logInferenceTranslationLoadingCancelled;
    case manotete_log_stage::TranslationLoadingFailed:
        return i18n::key::logInferenceTranslationLoadingFailed;
    case manotete_log_stage::VramBudget:
        return i18n::key::logInferenceVramBudget;
    case manotete_log_stage::GpuAttachError:
        return i18n::key::logInferenceGpuAttachError;
    case manotete_log_stage::TranslationCancelled:
        return i18n::key::logInferenceTranslationCancelled;
    case manotete_log_stage::TranslationFailed:
        return i18n::key::logInferenceTranslationFailed;
    case manotete_log_stage::ArenaOverflow:
        return i18n::key::logInferenceArenaOverflow;
    case manotete_log_stage::DeviceLost:
        return i18n::key::logInferenceDeviceLost;
    case manotete_log_stage::TranslationRequestInvalid:
        return i18n::key::logInferenceTranslationRequestInvalid;
    case manotete_log_stage::TranslationGpuAttachFailed:
        return i18n::key::logInferenceTranslationGpuAttachFailed;
    case manotete_log_stage::GpuDeviceCreateFailed:
        return i18n::key::logInferenceGpuDeviceCreateFailed;
    }

    return {};
}
} // namespace manotete::engine::inference
