#include "manotete/inference/api.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <optional>
#include <vector>

#include "manotete/inference/cancel.h"
#include "manotete/inference/gpu/vram.h"
#include "manotete/inference/log.h"
#include "manotete/inference/session.h"
#include "manotete/inference/tts/state.h"
#include "manotete/inference/tts/synthesizer.h"

namespace {
using manotete::inference::speaker_embedding;
using manotete::inference::speaker_inject;

constexpr std::int32_t warmup_frames = 2;
constexpr std::uint32_t seed = 42;
constexpr float frames_per_second = 12.5f;
constexpr float seconds_per_wide_char = 0.35f;
constexpr float seconds_per_latin_char = 0.12f;
constexpr float budget_margin = 2.0f;
constexpr std::int32_t budget_min_frames = 32;
constexpr std::int32_t budget_max_frames = 480;

std::int32_t frame_budget(const char *text) {
    std::size_t wide_chars = 0;
    std::size_t latin_chars = 0;

    for (const unsigned char *cursor =
             reinterpret_cast<const unsigned char *>(text);
         *cursor; ++cursor) {
        if (*cursor < 0x80) {
            const bool alnum = (*cursor >= '0' && *cursor <= '9') ||
                               (*cursor >= 'A' && *cursor <= 'Z') ||
                               (*cursor >= 'a' && *cursor <= 'z');

            latin_chars += static_cast<std::size_t>(alnum);
        } else if ((*cursor & 0xC0u) != 0x80u) {
            wide_chars += 1;
        }
    }

    const double seconds =
        static_cast<double>(wide_chars) * seconds_per_wide_char +
        static_cast<double>(latin_chars) * seconds_per_latin_char;

    const double budget = seconds * frames_per_second * budget_margin;
    std::int32_t frames = static_cast<std::int32_t>(budget + 0.999999);

    if (frames > budget_max_frames) {
        frames = budget_max_frames;
    }

    if (frames < budget_min_frames) {
        frames = budget_min_frames;
    }

    return frames;
}

/** Turns an escape from an exported entry point into the diagnostic its caller
    declares, so each boundary states only the stage codes that differ instead
    of carrying its own copy of the cancellation and failure clauses. */
template <typename result_type, typename body_type>
result_type guard_boundary(body_type &&body, manotete_log_stage cancelled_stage,
                           manotete_log_stage failed_stage,
                           result_type failure) {
    try {
        return body();
    } catch (const manotete::inference::cancelled_error &) {
        manotete::inference::log_record(manotete_log_level::Info,
                                        cancelled_stage);

        return failure;
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    }
}

/** The same boundary for an entry point that never installs a cancellation
    check, whose cancellation escape has to stay an ordinary failure. */
template <typename result_type, typename body_type>
result_type guard_boundary(body_type &&body, manotete_log_stage failed_stage,
                           result_type failure) {
    try {
        return body();
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    }
}

struct chunk_sink {
    manotete_audio_chunk_callback callback;
    void *userdata;
    std::size_t frames;
};

void chunk_forward(void *userdata, const float *samples,
                   std::size_t frame_count, std::int32_t sample_rate) {
    auto *sink = static_cast<chunk_sink *>(userdata);

    if (sink->callback != nullptr) {
        sink->callback(sink->userdata, samples, frame_count, sample_rate);
    }

    sink->frames += frame_count;
}

void warmup(manotete_inference &inference, bool (*cancelled)(void *userdata),
            void *cancelled_userdata) {
    try {
        const std::vector<float> speaker(manotete::inference::tts::spk_dim,
                                         0.0F);

        inference.tts->synthesize("a", "english", speaker, seed,
                                  static_cast<std::uint32_t>(warmup_frames),
                                  [cancelled, cancelled_userdata] {
                                      return cancelled != nullptr &&
                                             cancelled(cancelled_userdata);
                                  });

        manotete::inference::log_record(manotete_log_level::Info,
                                        manotete_log_stage::WarmedUp);
    } catch (const manotete::inference::cancelled_error &) {
        throw;
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::WarmupFailed);
    }
}
} // namespace

void manotete_inference_set_log(manotete_log_callback callback,
                                void *userdata) {
    manotete::inference::set_log_callback(callback, userdata);
}

manotete_inference *manotete_inference_create(const char *backbone_path,
                                              const char *mmproj_path,
                                              std::int32_t gpu_layers,
                                              bool (*cancelled)(void *userdata),
                                              void *cancelled_userdata) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    return guard_boundary<manotete_inference *>(
        [&]() -> manotete_inference * {
            if (backbone_path == nullptr || mmproj_path == nullptr) {
                manotete::inference::log_record(
                    manotete_log_level::Error,
                    manotete_log_stage::ModelPathMissing);

                return nullptr;
            }

            manotete::inference::log_record(manotete_log_level::Info,
                                            manotete_log_stage::BackboneLoading,
                                            backbone_path);

            manotete::inference::log_record(manotete_log_level::Info,
                                            manotete_log_stage::MmprojLoading,
                                            mmproj_path);

            auto inference = std::make_unique<manotete_inference>();

            inference->tts =
                std::make_unique<manotete::inference::tts::synthesizer>(
                    backbone_path, mmproj_path);

            manotete::inference::check_cancelled();

            manotete::inference::log_record(manotete_log_level::Info,
                                            manotete_log_stage::WeightsLoaded);

            const std::size_t budget =
                manotete::inference::prepare_device(*inference, gpu_layers);

            if (gpu_layers != 0) {
                const bool attached =
                    inference->gpu != nullptr && budget != 0 &&
                    inference->tts->gpu_attach(*inference->gpu, budget);

                if (attached) {
                    const std::size_t used = inference->gpu->allocated_bytes();

                    manotete::inference::log_record(
                        manotete_log_level::Info,
                        manotete_log_stage::GpuAttached,
                        static_cast<std::int64_t>(budget > used ? budget - used
                                                                : 0));
                } else if (inference->gpu != nullptr) {
                    manotete::inference::log_record(
                        manotete_log_level::Warning,
                        manotete_log_stage::GpuAttachFailed);
                }
            }

            inference->vram_budget = budget;
            manotete::inference::check_cancelled();

            manotete::inference::log_record(manotete_log_level::Info,
                                            manotete_log_stage::WarmingUp);

            warmup(*inference, cancelled, cancelled_userdata);
            manotete::inference::check_cancelled();

            manotete::inference::log_record(
                manotete_log_level::Info, manotete_log_stage::SpeechModelReady);

            return inference.release();
        },

        manotete_log_stage::ModelLoadingCancelled,
        manotete_log_stage::ModelLoadingFailed, nullptr);
}

void manotete_inference_destroy(manotete_inference *inference) {
    try {
        const std::unique_ptr<manotete_inference> session(inference);
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuAttachError);
    }
}

bool manotete_inference_synthesize(
    manotete_inference *inference, const char *text, const char *language,
    const void *speaker_data, std::size_t speaker_size,
    bool (*cancelled)(void *userdata), void *cancelled_userdata,
    float **out_samples, std::size_t *out_frame_count,
    std::int32_t *out_sample_rate) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    return guard_boundary<bool>(
        [&]() -> bool {
            if (inference == nullptr || inference->tts == nullptr ||
                text == nullptr || text[0] == '\0' || speaker_data == nullptr ||
                speaker_size == 0 || out_samples == nullptr ||
                out_frame_count == nullptr || out_sample_rate == nullptr) {
                return false;
            }

            *out_samples = nullptr;
            *out_frame_count = 0;
            *out_sample_rate = 0;

            if (manotete::inference::device_lost(*inference)) {
                return false;
            }

            const std::optional<std::vector<float>> speaker =
                speaker_embedding(*inference, speaker_data, speaker_size,
                                  cancelled, cancelled_userdata);

            if (!speaker) {
                return false;
            }

            const std::int32_t budget = frame_budget(text);

            const manotete::inference::tts::synthesis result =
                inference->tts->synthesize(text, language, *speaker, seed,
                                           static_cast<std::uint32_t>(budget),
                                           [cancelled, cancelled_userdata] {
                                               return cancelled != nullptr &&
                                                      cancelled(
                                                          cancelled_userdata);
                                           });

            if (!result.completed || result.samples.empty()) {
                manotete::inference::log_record(
                    manotete_log_level::Warning,
                    result.completed
                        ? manotete_log_stage::SynthesisNoSamples
                        : manotete_log_stage::SynthesisBudgetReached);

                return false;
            }

            auto *samples = static_cast<float *>(
                std::malloc(sizeof(float) * result.samples.size()));

            if (samples == nullptr) {
                return false;
            }

            std::memcpy(samples, result.samples.data(),
                        sizeof(float) * result.samples.size());

            *out_samples = samples;
            *out_frame_count = result.samples.size();
            *out_sample_rate = inference->tts->sample_rate();
            return true;
        },

        manotete_log_stage::SynthesisCancelled,
        manotete_log_stage::SynthesisFailed, false);
}

bool manotete_inference_synthesize_stream(
    manotete_inference *inference, const char *text, const char *language,
    const void *speaker_data, std::size_t speaker_size,
    bool (*cancelled)(void *userdata), void *cancelled_userdata,
    manotete_audio_chunk_callback on_chunk, void *chunk_userdata) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    return guard_boundary<bool>(
        [&]() -> bool {
            if (inference == nullptr || inference->tts == nullptr ||
                text == nullptr || text[0] == '\0' || speaker_data == nullptr ||
                speaker_size == 0 || on_chunk == nullptr) {
                return false;
            }

            if (manotete::inference::device_lost(*inference)) {
                return false;
            }

            const std::optional<std::vector<float>> speaker =
                speaker_embedding(*inference, speaker_data, speaker_size,
                                  cancelled, cancelled_userdata);

            if (!speaker) {
                return false;
            }

            const std::int32_t budget = frame_budget(text);

            chunk_sink sink{on_chunk, chunk_userdata, 0};

            const bool completed = inference->tts->synthesize_stream(
                text, language, *speaker, seed,
                static_cast<std::uint32_t>(budget),
                [cancelled, cancelled_userdata] {
                    return cancelled != nullptr &&
                           cancelled(cancelled_userdata);
                },

                [&sink](const float *samples, std::size_t frame_count,
                        std::int32_t sample_rate) {
                    chunk_forward(&sink, samples, frame_count, sample_rate);
                });

            if (!completed) {
                manotete::inference::log_record(
                    manotete_log_level::Warning,
                    manotete_log_stage::SynthesisBudgetReached);

                return false;
            }

            if (sink.frames == 0) {
                manotete::inference::log_record(
                    manotete_log_level::Warning,
                    manotete_log_stage::SynthesisNoSamples);

                return false;
            }

            return true;
        },

        manotete_log_stage::SynthesisCancelled,
        manotete_log_stage::SynthesisFailed, false);
}

bool manotete_inference_prepare_speaker(manotete_inference *inference,
                                        const void *speaker_data,
                                        std::size_t speaker_size,
                                        bool (*cancelled)(void *userdata),
                                        void *cancelled_userdata) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    return guard_boundary<bool>(
        [&]() -> bool {
            if (inference == nullptr || inference->tts == nullptr ||
                speaker_data == nullptr || speaker_size == 0) {
                return false;
            }

            if (manotete::inference::device_lost(*inference)) {
                return false;
            }

            return speaker_embedding(*inference, speaker_data, speaker_size,
                                     cancelled, cancelled_userdata)
                .has_value();
        },

        manotete_log_stage::SpeakerPrepareCancelled,
        manotete_log_stage::SpeakerPrepareFailed, false);
}

bool manotete_inference_extract_speaker(manotete_inference *inference,
                                        const void *speaker_data,
                                        std::size_t speaker_size,
                                        bool (*cancelled)(void *userdata),
                                        void *cancelled_userdata,
                                        float **out_embedding,
                                        std::size_t *out_float_count) {
    const manotete::inference::cancel_scope scope(cancelled,
                                                  cancelled_userdata);

    return guard_boundary<bool>(
        [&]() -> bool {
            if (inference == nullptr || inference->tts == nullptr ||
                speaker_data == nullptr || speaker_size == 0 ||
                out_embedding == nullptr || out_float_count == nullptr) {
                return false;
            }

            *out_embedding = nullptr;
            *out_float_count = 0;

            if (manotete::inference::device_lost(*inference)) {
                return false;
            }

            const std::optional<std::vector<float>> speaker =
                speaker_embedding(*inference, speaker_data, speaker_size,
                                  cancelled, cancelled_userdata);

            if (!speaker || speaker->empty()) {
                return false;
            }

            auto *block = static_cast<float *>(
                std::malloc(sizeof(float) * speaker->size()));

            if (block == nullptr) {
                return false;
            }

            std::memcpy(block, speaker->data(),
                        sizeof(float) * speaker->size());

            *out_embedding = block;
            *out_float_count = speaker->size();
            return true;
        },

        manotete_log_stage::SpeakerExtractCancelled,
        manotete_log_stage::SpeakerExtractFailed, false);
}

bool manotete_inference_inject_speaker(manotete_inference *inference,
                                       const float *embedding,
                                       std::size_t float_count,
                                       const void *speaker_data,
                                       std::size_t speaker_size) {
    return guard_boundary<bool>(
        [&]() -> bool {
            if (inference == nullptr || inference->tts == nullptr ||
                embedding == nullptr || speaker_data == nullptr ||
                speaker_size == 0 ||
                float_count != static_cast<std::size_t>(
                                   manotete::inference::tts::spk_dim)) {
                return false;
            }

            if (manotete::inference::device_lost(*inference)) {
                return false;
            }

            speaker_inject(*inference, embedding, float_count, speaker_data,
                           speaker_size);

            return true;
        },

        manotete_log_stage::SpeakerInjectFailed, false);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool manotete_inference_query_vram(std::size_t *out_free,
                                   std::size_t *out_total) {
    try {
        const std::optional<manotete::inference::gpu::vram> probed =
            manotete::inference::gpu::probe_vram();

        if (!probed) {
            return false;
        }

        if (out_free != nullptr) {
            *out_free = probed->free_bytes;
        }

        if (out_total != nullptr) {
            *out_total = probed->total_bytes;
        }

        return true;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuNotAttachable);

        return false;
    }
}

void manotete_inference_free(void *memory) { std::free(memory); }
