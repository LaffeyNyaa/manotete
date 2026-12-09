#include "manotete/engine/inference/log_forward.h"

#include <bit>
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
    case manotete_log_stage::BackboneLoading:
        return i18n::key::logInferenceBackboneLoading;
    case manotete_log_stage::MmprojLoading:
        return i18n::key::logInferenceMmprojLoading;
    case manotete_log_stage::BackboneParsing:
        return i18n::key::logInferenceBackboneParsing;
    case manotete_log_stage::MmprojParsing:
        return i18n::key::logInferenceMmprojParsing;
    case manotete_log_stage::BackboneLayersLoaded:
        return i18n::key::logInferenceBackboneLayersLoaded;
    case manotete_log_stage::PredictorWeightsLoaded:
        return i18n::key::logInferencePredictorWeightsLoaded;
    case manotete_log_stage::DecoderWeightsLoaded:
        return i18n::key::logInferenceDecoderWeightsLoaded;
    case manotete_log_stage::EncoderWeightsLoaded:
        return i18n::key::logInferenceEncoderWeightsLoaded;
    case manotete_log_stage::WeightsLoaded:
        return i18n::key::logInferenceWeightsLoaded;
    case manotete_log_stage::SpeechModelReady:
        return i18n::key::logInferenceSpeechModelReady;
    case manotete_log_stage::ModelLoadingCancelled:
        return i18n::key::logInferenceModelLoadingCancelled;
    case manotete_log_stage::ModelLoadingFailed:
        return i18n::key::logInferenceModelLoadingFailed;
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
    case manotete_log_stage::GpuAttached:
        return i18n::key::logInferenceGpuAttached;
    case manotete_log_stage::GpuAttachFailed:
        return i18n::key::logInferenceGpuAttachFailed;
    case manotete_log_stage::GpuReserveFailed:
        return i18n::key::logInferenceGpuReserveFailed;
    case manotete_log_stage::GpuNotAttachable:
        return i18n::key::logInferenceGpuNotAttachable;
    case manotete_log_stage::GpuBudgetShort:
        return i18n::key::logInferenceGpuBudgetShort;
    case manotete_log_stage::GpuAdapterShort:
        return i18n::key::logInferenceGpuAdapterShort;
    case manotete_log_stage::GpuWeightsUnfit:
        return i18n::key::logInferenceGpuWeightsUnfit;
    case manotete_log_stage::GpuPrewarmFailed:
        return i18n::key::logInferenceGpuPrewarmFailed;
    case manotete_log_stage::GpuAttachError:
        return i18n::key::logInferenceGpuAttachError;
    case manotete_log_stage::Code2WavAttachError:
        return i18n::key::logInferenceCode2WavAttachError;
    case manotete_log_stage::WarmingUp:
        return i18n::key::logInferenceWarmingUp;
    case manotete_log_stage::WarmedUp:
        return i18n::key::logInferenceWarmedUp;
    case manotete_log_stage::WarmupFailed:
        return i18n::key::logInferenceWarmupFailed;
    case manotete_log_stage::SpeakerEmbeddingElapsed:
        return i18n::key::logInferenceSpeakerEmbeddingElapsed;
    case manotete_log_stage::Generated:
        return i18n::key::logInferenceGenerated;
    case manotete_log_stage::WaveformDecoded:
        return i18n::key::logInferenceWaveformDecoded;
    case manotete_log_stage::WaveDigest:
        return i18n::key::logInferenceWaveDigest;
    case manotete_log_stage::SynthesisNoSamples:
        return i18n::key::logInferenceSynthesisNoSamples;
    case manotete_log_stage::SynthesisBudgetReached:
        return i18n::key::logInferenceSynthesisBudgetReached;
    case manotete_log_stage::SynthesisCancelled:
        return i18n::key::logInferenceSynthesisCancelled;
    case manotete_log_stage::SynthesisFailed:
        return i18n::key::logInferenceSynthesisFailed;
    case manotete_log_stage::SpeakerPrepareCancelled:
        return i18n::key::logInferenceSpeakerPrepareCancelled;
    case manotete_log_stage::SpeakerPrepareFailed:
        return i18n::key::logInferenceSpeakerPrepareFailed;
    case manotete_log_stage::SpeakerExtractCancelled:
        return i18n::key::logInferenceSpeakerExtractCancelled;
    case manotete_log_stage::SpeakerExtractFailed:
        return i18n::key::logInferenceSpeakerExtractFailed;
    case manotete_log_stage::SpeakerInjectFailed:
        return i18n::key::logInferenceSpeakerInjectFailed;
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
    case manotete_log_stage::Code2WavResetError:
        return i18n::key::logInferenceCode2WavResetError;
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
    case manotete_log_stage::BackboneLoading:
    case manotete_log_stage::MmprojLoading:
    case manotete_log_stage::BackboneParsing:
    case manotete_log_stage::MmprojParsing:
    case manotete_log_stage::TranslationLoading:
    case manotete_log_stage::GpuReserveFailed:
        core::log_message(severity, key, message);
        break;

    case manotete_log_stage::WaveDigest: {
        const std::uint64_t packed = static_cast<std::uint64_t>(third);

        const float peak =
            std::bit_cast<float>(static_cast<std::uint32_t>(packed >> 32));

        const float rms =
            std::bit_cast<float>(static_cast<std::uint32_t>(packed));

        core::log_message(severity, key, static_cast<unsigned long long>(first),
                          static_cast<unsigned long long>(second),
                          static_cast<double>(peak), static_cast<double>(rms));

        break;
    }
    case manotete_log_stage::BackboneLayersLoaded:
    case manotete_log_stage::TranslationGpuAttached:
    case manotete_log_stage::VramBudget:
    case manotete_log_stage::GpuAttached:
    case manotete_log_stage::SpeakerEmbeddingElapsed:
    case manotete_log_stage::WaveformDecoded:
        core::log_message(severity, key, static_cast<long long>(first));
        break;
    case manotete_log_stage::GpuBudgetShort:
    case manotete_log_stage::GpuAdapterShort:
        core::log_message(severity, key, static_cast<long long>(first),
                          static_cast<long long>(second));

        break;
    case manotete_log_stage::Generated:
    case manotete_log_stage::ArenaOverflow:
        core::log_message(severity, key, static_cast<long long>(first),
                          static_cast<long long>(second),
                          static_cast<long long>(third));

        break;
    case manotete_log_stage::DeviceLost:
        core::log_message(core::log_level::Error, key);
        break;
    case manotete_log_stage::ModelPathMissing:
    case manotete_log_stage::PredictorWeightsLoaded:
    case manotete_log_stage::DecoderWeightsLoaded:
    case manotete_log_stage::EncoderWeightsLoaded:
    case manotete_log_stage::WeightsLoaded:
    case manotete_log_stage::SpeechModelReady:
    case manotete_log_stage::ModelLoadingCancelled:
    case manotete_log_stage::ModelLoadingFailed:
    case manotete_log_stage::TranslationWeightsLoaded:
    case manotete_log_stage::TranslationModelReady:
    case manotete_log_stage::TranslationLoadingCancelled:
    case manotete_log_stage::TranslationLoadingFailed:
    case manotete_log_stage::GpuAttachFailed:
    case manotete_log_stage::GpuNotAttachable:
    case manotete_log_stage::GpuWeightsUnfit:
    case manotete_log_stage::GpuPrewarmFailed:
    case manotete_log_stage::GpuAttachError:
    case manotete_log_stage::Code2WavAttachError:
    case manotete_log_stage::WarmingUp:
    case manotete_log_stage::WarmedUp:
    case manotete_log_stage::WarmupFailed:
    case manotete_log_stage::SynthesisNoSamples:
    case manotete_log_stage::SynthesisBudgetReached:
    case manotete_log_stage::SynthesisCancelled:
    case manotete_log_stage::SynthesisFailed:
    case manotete_log_stage::SpeakerPrepareCancelled:
    case manotete_log_stage::SpeakerPrepareFailed:
    case manotete_log_stage::SpeakerExtractCancelled:
    case manotete_log_stage::SpeakerExtractFailed:
    case manotete_log_stage::SpeakerInjectFailed:
    case manotete_log_stage::TranslationCancelled:
    case manotete_log_stage::TranslationFailed:
    case manotete_log_stage::TranslationRequestInvalid:
    case manotete_log_stage::TranslationGpuAttachFailed:
    case manotete_log_stage::GpuDeviceCreateFailed:
    case manotete_log_stage::Code2WavResetError:
        core::log_message(severity, key);
        break;
    }
}

} // namespace manotete::engine::inference
