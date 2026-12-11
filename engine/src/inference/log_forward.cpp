#include "manotete/engine/inference/log_forward.h"

#include <cstdint>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::inference {
namespace {
core::log_level to_core_level(manotete_log_level level) {
    switch (level) {
    case manotete_log_level::Info:
        return core::log_level::Info;
    case manotete_log_level::Warning:
        return core::log_level::Warning;
    default:
        return core::log_level::Error;
    }
}
} // namespace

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

void forward_log(manotete_log_level level, manotete_log_stage stage,
                 std::int64_t first, std::int64_t second, std::int64_t third,
                 const char *text) {
    const core::log_level severity = to_core_level(level);
    const std::string_view key = log_stage_key(stage);
    const char *const message = text != nullptr ? text : "";

    switch (stage) {
    case manotete_log_stage::GgufParsed:
    case manotete_log_stage::TranslationLoading:
        core::log_message(severity, key, message);
        break;

    case manotete_log_stage::TranslationGpuAttached:
    case manotete_log_stage::VramBudget:
        core::log_message(severity, key, static_cast<long long>(first));
        break;

    case manotete_log_stage::ArenaOverflow:
        core::log_message(severity, key, static_cast<long long>(first),
                          static_cast<long long>(second),
                          static_cast<long long>(third));

        break;
    case manotete_log_stage::DeviceLost:
        core::log_message(core::log_level::Error, key);
        break;
    case manotete_log_stage::ModelPathMissing:
    case manotete_log_stage::TranslationWeightsLoaded:
    case manotete_log_stage::TranslationModelReady:
    case manotete_log_stage::TranslationLoadingCancelled:
    case manotete_log_stage::TranslationLoadingFailed:
    case manotete_log_stage::GpuAttachError:
    case manotete_log_stage::TranslationCancelled:
    case manotete_log_stage::TranslationFailed:
    case manotete_log_stage::TranslationRequestInvalid:
    case manotete_log_stage::TranslationGpuAttachFailed:
    case manotete_log_stage::GpuDeviceCreateFailed:
        core::log_message(severity, key);
        break;
    }
}
} // namespace manotete::engine::inference
