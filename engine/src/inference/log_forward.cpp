#include "mano/engine/inference/log_forward.h"

#include <cstdint>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

namespace mano::engine::inference {

namespace {

core::log_level to_core_level(mano_log_level level) {
    switch (level) {
    case mano_log_level::Info:
        return core::log_level::Info;
    case mano_log_level::Warning:
        return core::log_level::Warning;
    default:
        return core::log_level::Error;
    }
}

} // namespace

void forward_log(mano_log_level level, mano_log_stage stage, std::int64_t first,
                 std::int64_t second, std::int64_t third, const char *text) {
    const core::log_level severity = to_core_level(level);
    const char *const message = text != nullptr ? text : "";

    switch (stage) {
    case mano_log_stage::ModelPathMissing:
        core::log_message(severity, i18n::key::logInferenceModelPathMissing);
        break;
    case mano_log_stage::GgufParsed:
        core::log_message(severity, i18n::key::logInferenceGgufParsed, message);
        break;
    case mano_log_stage::BackboneLoading:
        core::log_message(severity, i18n::key::logInferenceBackboneLoading,
                          message);

        break;
    case mano_log_stage::MmprojLoading:
        core::log_message(severity, i18n::key::logInferenceMmprojLoading,
                          message);

        break;
    case mano_log_stage::BackboneParsing:
        core::log_message(severity, i18n::key::logInferenceBackboneParsing,
                          message);

        break;
    case mano_log_stage::MmprojParsing:
        core::log_message(severity, i18n::key::logInferenceMmprojParsing,
                          message);

        break;
    case mano_log_stage::BackboneLayersLoaded:
        core::log_message(severity, i18n::key::logInferenceBackboneLayersLoaded,
                          static_cast<long long>(first));

        break;
    case mano_log_stage::PredictorWeightsLoaded:
        core::log_message(severity,
                          i18n::key::logInferencePredictorWeightsLoaded);

        break;
    case mano_log_stage::DecoderWeightsLoaded:
        core::log_message(severity,
                          i18n::key::logInferenceDecoderWeightsLoaded);

        break;
    case mano_log_stage::EncoderWeightsLoaded:
        core::log_message(severity,
                          i18n::key::logInferenceEncoderWeightsLoaded);

        break;
    case mano_log_stage::WeightsLoaded:
        core::log_message(severity, i18n::key::logInferenceWeightsLoaded);
        break;
    case mano_log_stage::SpeechModelReady:
        core::log_message(severity, i18n::key::logInferenceSpeechModelReady);
        break;
    case mano_log_stage::ModelLoadingCancelled:
        core::log_message(severity,
                          i18n::key::logInferenceModelLoadingCancelled);

        break;
    case mano_log_stage::ModelLoadingFailed:
        core::log_message(severity, i18n::key::logInferenceModelLoadingFailed,
                          message);

        break;
    case mano_log_stage::TranslationLoading:
        core::log_message(severity, i18n::key::logInferenceTranslationLoading,
                          message);

        break;
    case mano_log_stage::TranslationWeightsLoaded:
        core::log_message(severity,
                          i18n::key::logInferenceTranslationWeightsLoaded);

        break;
    case mano_log_stage::TranslationGpuAttached:
        core::log_message(severity,
                          i18n::key::logInferenceTranslationGpuAttached,
                          static_cast<long long>(first));

        break;
    case mano_log_stage::TranslationModelReady:
        core::log_message(severity,
                          i18n::key::logInferenceTranslationModelReady);

        break;
    case mano_log_stage::TranslationLoadingCancelled:
        core::log_message(severity,
                          i18n::key::logInferenceTranslationLoadingCancelled);

        break;
    case mano_log_stage::TranslationLoadingFailed:
        core::log_message(
            severity, i18n::key::logInferenceTranslationLoadingFailed, message);

        break;
    case mano_log_stage::VramBudget:
        core::log_message(severity, i18n::key::logInferenceVramBudget,
                          static_cast<long long>(first));

        break;
    case mano_log_stage::GpuAttached:
        core::log_message(severity, i18n::key::logInferenceGpuAttached,
                          static_cast<long long>(first));

        break;
    case mano_log_stage::GpuAttachFailed:
        core::log_message(severity, i18n::key::logInferenceGpuAttachFailed);
        break;
    case mano_log_stage::GpuReserveFailed:
        core::log_message(severity, i18n::key::logInferenceGpuReserveFailed,
                          message);

        break;
    case mano_log_stage::GpuNotAttachable:
        core::log_message(severity, i18n::key::logInferenceGpuNotAttachable);
        break;
    case mano_log_stage::GpuBudgetShort:
        core::log_message(severity, i18n::key::logInferenceGpuBudgetShort,
                          static_cast<long long>(first),
                          static_cast<long long>(second));

        break;
    case mano_log_stage::GpuAdapterShort:
        core::log_message(severity, i18n::key::logInferenceGpuAdapterShort,
                          static_cast<long long>(first),
                          static_cast<long long>(second));

        break;
    case mano_log_stage::GpuWeightsUnfit:
        core::log_message(severity, i18n::key::logInferenceGpuWeightsUnfit);
        break;
    case mano_log_stage::GpuPrewarmFailed:
        core::log_message(severity, i18n::key::logInferenceGpuPrewarmFailed);
        break;
    case mano_log_stage::GpuAttachError:
        core::log_message(severity, i18n::key::logInferenceGpuAttachError,
                          message);

        break;
    case mano_log_stage::Code2WavAttachError:
        core::log_message(severity, i18n::key::logInferenceCode2WavAttachError,
                          message);

        break;
    case mano_log_stage::WarmingUp:
        core::log_message(severity, i18n::key::logInferenceWarmingUp);
        break;
    case mano_log_stage::WarmedUp:
        core::log_message(severity, i18n::key::logInferenceWarmedUp);
        break;
    case mano_log_stage::WarmupFailed:
        core::log_message(severity, i18n::key::logInferenceWarmupFailed,
                          message);

        break;
    case mano_log_stage::SpeakerEmbeddingElapsed:
        core::log_message(severity,
                          i18n::key::logInferenceSpeakerEmbeddingElapsed,
                          static_cast<long long>(first));

        break;
    case mano_log_stage::Generated:
        core::log_message(severity, i18n::key::logInferenceGenerated,
                          static_cast<long long>(first),
                          static_cast<long long>(second),
                          static_cast<long long>(third));

        break;
    case mano_log_stage::WaveformDecoded:
        core::log_message(severity, i18n::key::logInferenceWaveformDecoded,
                          static_cast<long long>(first));

        break;
    case mano_log_stage::WaveDigest:
        core::log_message(severity, i18n::key::logInferenceWaveDigest, message);
        break;
    case mano_log_stage::SynthesisNoSamples:
        core::log_message(severity, i18n::key::logInferenceSynthesisNoSamples);
        break;
    case mano_log_stage::SynthesisBudgetReached:
        core::log_message(severity,
                          i18n::key::logInferenceSynthesisBudgetReached);

        break;
    case mano_log_stage::SynthesisCancelled:
        core::log_message(severity, i18n::key::logInferenceSynthesisCancelled);
        break;
    case mano_log_stage::SynthesisFailed:
        core::log_message(severity, i18n::key::logInferenceSynthesisFailed,
                          message);

        break;
    case mano_log_stage::SpeakerPrepareCancelled:
        core::log_message(severity,
                          i18n::key::logInferenceSpeakerPrepareCancelled);

        break;
    case mano_log_stage::SpeakerPrepareFailed:
        core::log_message(severity, i18n::key::logInferenceSpeakerPrepareFailed,
                          message);

        break;
    case mano_log_stage::SpeakerExtractCancelled:
        core::log_message(severity,
                          i18n::key::logInferenceSpeakerExtractCancelled);

        break;
    case mano_log_stage::SpeakerExtractFailed:
        core::log_message(severity, i18n::key::logInferenceSpeakerExtractFailed,
                          message);

        break;
    case mano_log_stage::SpeakerInjectFailed:
        core::log_message(severity, i18n::key::logInferenceSpeakerInjectFailed,
                          message);

        break;
    case mano_log_stage::TranslationCancelled:
        core::log_message(severity,
                          i18n::key::logInferenceTranslationCancelled);

        break;
    case mano_log_stage::TranslationFailed:
        core::log_message(severity, i18n::key::logInferenceTranslationFailed,
                          message);

        break;
    case mano_log_stage::ArenaOverflow:
        core::log_message(severity, i18n::key::logInferenceArenaOverflow,
                          static_cast<long long>(first),
                          static_cast<long long>(second),
                          static_cast<long long>(third));

        break;
    case mano_log_stage::DeviceLost:
        core::log_message(core::log_level::Error,
                          i18n::key::logInferenceDeviceLost);

        break;
    }
}

} // namespace mano::engine::inference
