#include "mano/engine/inference/log_forward.h"

#include <bit>
#include <cstdint>
#include <string_view>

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

std::string_view log_stage_key(mano_log_stage stage) {
    switch (stage) {
    case mano_log_stage::ModelPathMissing:
        return i18n::key::logInferenceModelPathMissing;
    case mano_log_stage::GgufParsed:
        return i18n::key::logInferenceGgufParsed;
    case mano_log_stage::BackboneLoading:
        return i18n::key::logInferenceBackboneLoading;
    case mano_log_stage::MmprojLoading:
        return i18n::key::logInferenceMmprojLoading;
    case mano_log_stage::BackboneParsing:
        return i18n::key::logInferenceBackboneParsing;
    case mano_log_stage::MmprojParsing:
        return i18n::key::logInferenceMmprojParsing;
    case mano_log_stage::BackboneLayersLoaded:
        return i18n::key::logInferenceBackboneLayersLoaded;
    case mano_log_stage::PredictorWeightsLoaded:
        return i18n::key::logInferencePredictorWeightsLoaded;
    case mano_log_stage::DecoderWeightsLoaded:
        return i18n::key::logInferenceDecoderWeightsLoaded;
    case mano_log_stage::EncoderWeightsLoaded:
        return i18n::key::logInferenceEncoderWeightsLoaded;
    case mano_log_stage::WeightsLoaded:
        return i18n::key::logInferenceWeightsLoaded;
    case mano_log_stage::SpeechModelReady:
        return i18n::key::logInferenceSpeechModelReady;
    case mano_log_stage::ModelLoadingCancelled:
        return i18n::key::logInferenceModelLoadingCancelled;
    case mano_log_stage::ModelLoadingFailed:
        return i18n::key::logInferenceModelLoadingFailed;
    case mano_log_stage::TranslationLoading:
        return i18n::key::logInferenceTranslationLoading;
    case mano_log_stage::TranslationWeightsLoaded:
        return i18n::key::logInferenceTranslationWeightsLoaded;
    case mano_log_stage::TranslationGpuAttached:
        return i18n::key::logInferenceTranslationGpuAttached;
    case mano_log_stage::TranslationModelReady:
        return i18n::key::logInferenceTranslationModelReady;
    case mano_log_stage::TranslationLoadingCancelled:
        return i18n::key::logInferenceTranslationLoadingCancelled;
    case mano_log_stage::TranslationLoadingFailed:
        return i18n::key::logInferenceTranslationLoadingFailed;
    case mano_log_stage::VramBudget:
        return i18n::key::logInferenceVramBudget;
    case mano_log_stage::GpuAttached:
        return i18n::key::logInferenceGpuAttached;
    case mano_log_stage::GpuAttachFailed:
        return i18n::key::logInferenceGpuAttachFailed;
    case mano_log_stage::GpuReserveFailed:
        return i18n::key::logInferenceGpuReserveFailed;
    case mano_log_stage::GpuNotAttachable:
        return i18n::key::logInferenceGpuNotAttachable;
    case mano_log_stage::GpuBudgetShort:
        return i18n::key::logInferenceGpuBudgetShort;
    case mano_log_stage::GpuAdapterShort:
        return i18n::key::logInferenceGpuAdapterShort;
    case mano_log_stage::GpuWeightsUnfit:
        return i18n::key::logInferenceGpuWeightsUnfit;
    case mano_log_stage::GpuPrewarmFailed:
        return i18n::key::logInferenceGpuPrewarmFailed;
    case mano_log_stage::GpuAttachError:
        return i18n::key::logInferenceGpuAttachError;
    case mano_log_stage::Code2WavAttachError:
        return i18n::key::logInferenceCode2WavAttachError;
    case mano_log_stage::WarmingUp:
        return i18n::key::logInferenceWarmingUp;
    case mano_log_stage::WarmedUp:
        return i18n::key::logInferenceWarmedUp;
    case mano_log_stage::WarmupFailed:
        return i18n::key::logInferenceWarmupFailed;
    case mano_log_stage::SpeakerEmbeddingElapsed:
        return i18n::key::logInferenceSpeakerEmbeddingElapsed;
    case mano_log_stage::Generated:
        return i18n::key::logInferenceGenerated;
    case mano_log_stage::WaveformDecoded:
        return i18n::key::logInferenceWaveformDecoded;
    case mano_log_stage::WaveDigest:
        return i18n::key::logInferenceWaveDigest;
    case mano_log_stage::SynthesisNoSamples:
        return i18n::key::logInferenceSynthesisNoSamples;
    case mano_log_stage::SynthesisBudgetReached:
        return i18n::key::logInferenceSynthesisBudgetReached;
    case mano_log_stage::SynthesisCancelled:
        return i18n::key::logInferenceSynthesisCancelled;
    case mano_log_stage::SynthesisFailed:
        return i18n::key::logInferenceSynthesisFailed;
    case mano_log_stage::SpeakerPrepareCancelled:
        return i18n::key::logInferenceSpeakerPrepareCancelled;
    case mano_log_stage::SpeakerPrepareFailed:
        return i18n::key::logInferenceSpeakerPrepareFailed;
    case mano_log_stage::SpeakerExtractCancelled:
        return i18n::key::logInferenceSpeakerExtractCancelled;
    case mano_log_stage::SpeakerExtractFailed:
        return i18n::key::logInferenceSpeakerExtractFailed;
    case mano_log_stage::SpeakerInjectFailed:
        return i18n::key::logInferenceSpeakerInjectFailed;
    case mano_log_stage::TranslationCancelled:
        return i18n::key::logInferenceTranslationCancelled;
    case mano_log_stage::TranslationFailed:
        return i18n::key::logInferenceTranslationFailed;
    case mano_log_stage::ArenaOverflow:
        return i18n::key::logInferenceArenaOverflow;
    case mano_log_stage::DeviceLost:
        return i18n::key::logInferenceDeviceLost;
    case mano_log_stage::TranslationRequestInvalid:
        return i18n::key::logInferenceTranslationRequestInvalid;
    case mano_log_stage::TranslationGpuAttachFailed:
        return i18n::key::logInferenceTranslationGpuAttachFailed;
    case mano_log_stage::GpuDeviceCreateFailed:
        return i18n::key::logInferenceGpuDeviceCreateFailed;
    case mano_log_stage::Code2WavResetError:
        return i18n::key::logInferenceCode2WavResetError;
    }

    return {};
}

void forward_log(mano_log_level level, mano_log_stage stage, std::int64_t first,
                 std::int64_t second, std::int64_t third, const char *text) {
    const core::log_level severity = to_core_level(level);
    const std::string_view key = log_stage_key(stage);
    const char *const message = text != nullptr ? text : "";

    switch (stage) {
    case mano_log_stage::GgufParsed:
    case mano_log_stage::BackboneLoading:
    case mano_log_stage::MmprojLoading:
    case mano_log_stage::BackboneParsing:
    case mano_log_stage::MmprojParsing:
    case mano_log_stage::TranslationLoading:
    case mano_log_stage::GpuReserveFailed:
        core::log_message(severity, key, message);
        break;

    case mano_log_stage::WaveDigest: {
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
    case mano_log_stage::BackboneLayersLoaded:
    case mano_log_stage::TranslationGpuAttached:
    case mano_log_stage::VramBudget:
    case mano_log_stage::GpuAttached:
    case mano_log_stage::SpeakerEmbeddingElapsed:
    case mano_log_stage::WaveformDecoded:
        core::log_message(severity, key, static_cast<long long>(first));
        break;
    case mano_log_stage::GpuBudgetShort:
    case mano_log_stage::GpuAdapterShort:
        core::log_message(severity, key, static_cast<long long>(first),
                          static_cast<long long>(second));

        break;
    case mano_log_stage::Generated:
    case mano_log_stage::ArenaOverflow:
        core::log_message(severity, key, static_cast<long long>(first),
                          static_cast<long long>(second),
                          static_cast<long long>(third));

        break;
    case mano_log_stage::DeviceLost:
        core::log_message(core::log_level::Error, key);
        break;
    case mano_log_stage::ModelPathMissing:
    case mano_log_stage::PredictorWeightsLoaded:
    case mano_log_stage::DecoderWeightsLoaded:
    case mano_log_stage::EncoderWeightsLoaded:
    case mano_log_stage::WeightsLoaded:
    case mano_log_stage::SpeechModelReady:
    case mano_log_stage::ModelLoadingCancelled:
    case mano_log_stage::ModelLoadingFailed:
    case mano_log_stage::TranslationWeightsLoaded:
    case mano_log_stage::TranslationModelReady:
    case mano_log_stage::TranslationLoadingCancelled:
    case mano_log_stage::TranslationLoadingFailed:
    case mano_log_stage::GpuAttachFailed:
    case mano_log_stage::GpuNotAttachable:
    case mano_log_stage::GpuWeightsUnfit:
    case mano_log_stage::GpuPrewarmFailed:
    case mano_log_stage::GpuAttachError:
    case mano_log_stage::Code2WavAttachError:
    case mano_log_stage::WarmingUp:
    case mano_log_stage::WarmedUp:
    case mano_log_stage::WarmupFailed:
    case mano_log_stage::SynthesisNoSamples:
    case mano_log_stage::SynthesisBudgetReached:
    case mano_log_stage::SynthesisCancelled:
    case mano_log_stage::SynthesisFailed:
    case mano_log_stage::SpeakerPrepareCancelled:
    case mano_log_stage::SpeakerPrepareFailed:
    case mano_log_stage::SpeakerExtractCancelled:
    case mano_log_stage::SpeakerExtractFailed:
    case mano_log_stage::SpeakerInjectFailed:
    case mano_log_stage::TranslationCancelled:
    case mano_log_stage::TranslationFailed:
    case mano_log_stage::TranslationRequestInvalid:
    case mano_log_stage::TranslationGpuAttachFailed:
    case mano_log_stage::GpuDeviceCreateFailed:
    case mano_log_stage::Code2WavResetError:
        core::log_message(severity, key);
        break;
    }
}

} // namespace mano::engine::inference
