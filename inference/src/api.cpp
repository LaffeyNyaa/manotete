#include "mano/inference/api.h"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "mano/inference/cancel.h"
#include "mano/inference/gpu/device.h"
#include "mano/inference/gpu/vram.h"
#include "mano/inference/log.h"
#include "mano/inference/session.h"
#include "mano/inference/tts/state.h"
#include "mano/inference/tts/synthesizer.h"

namespace {

constexpr std::int32_t warmup_frames = 2;
constexpr std::uint32_t seed = 42;
constexpr float frames_per_second = 12.5f;
constexpr float seconds_per_wide_char = 0.35f;
constexpr float seconds_per_latin_char = 0.12f;
constexpr float budget_margin = 2.0f;
constexpr std::int32_t budget_min_frames = 32;
constexpr std::int32_t budget_max_frames = 480;

std::uint64_t speaker_hash(const void *data, std::size_t size) {
    const unsigned char *cursor = static_cast<const unsigned char *>(data);
    std::uint64_t hash = 1469598103934665603ULL;

    while (size >= sizeof(std::uint64_t)) {
        std::uint64_t word;
        std::memcpy(&word, cursor, sizeof(word));
        hash = (hash ^ word) * 1099511628211ULL;
        cursor += sizeof(std::uint64_t);
        size -= sizeof(std::uint64_t);
    }

    for (std::size_t index = 0; index < size; ++index) {
        hash = (hash ^ cursor[index]) * 1099511628211ULL;
    }

    return hash;
}

const mano_inference_speaker *speaker_find(const mano_inference &inference,
                                           std::uint64_t hash) {
    for (const mano_inference_speaker &speaker : inference.speakers) {
        if (speaker.hash == hash && !speaker.embedding.empty()) {
            return &speaker;
        }
    }

    return nullptr;
}

mano_inference_speaker *speaker_reserve(mano_inference &inference) {
    mano_inference_speaker &speaker =
        inference.speakers[inference.speaker_cursor];

    inference.speaker_cursor =
        (inference.speaker_cursor + 1) % mano::inference::speaker_cache_size;

    speaker.embedding.clear();
    speaker.hash = 0;
    return &speaker;
}

const mano_inference_speaker *
speaker_embedding(mano_inference &inference, const void *speaker_data,
                  std::size_t speaker_size, bool (*cancelled)(void *userdata),
                  void *cancelled_userdata) {
    const std::uint64_t hash = speaker_hash(speaker_data, speaker_size);
    const mano_inference_speaker *cached = speaker_find(inference, hash);

    if (cached != nullptr) {
        return cached;
    }

    if (cancelled != nullptr && cancelled(cancelled_userdata)) {
        return nullptr;
    }

    const std::uint64_t encode_started = mano::inference::now_ms();

    std::vector<float> embedding = inference.tts->encode_speaker(
        std::span(static_cast<const std::byte *>(speaker_data), speaker_size));

    mano::inference::log_elapsed(mano_log_level::Info,
                                 mano_log_stage::SpeakerEmbeddingElapsed,
                                 encode_started);

    if (cancelled != nullptr && cancelled(cancelled_userdata)) {
        return nullptr;
    }

    mano_inference_speaker *entry = speaker_reserve(inference);
    entry->embedding = std::move(embedding);
    entry->hash = hash;
    return entry;
}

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
        } else if ((*cursor & 0xC0) != 0x80) {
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

struct chunk_sink {
    mano_audio_chunk_callback callback;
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

void warmup(mano_inference &inference, bool (*cancelled)(void *userdata),
            void *cancelled_userdata) {
    try {
        const std::vector<float> speaker(mano::inference::tts::spk_dim, 0.0F);

        inference.tts->synthesize("a", "english", speaker, seed,
                                  static_cast<std::uint32_t>(warmup_frames),
                                  [cancelled, cancelled_userdata] {
                                      return cancelled != nullptr &&
                                             cancelled(cancelled_userdata);
                                  });

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::WarmedUp);
    } catch (const mano::inference::cancelled_error &) {
        throw;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::WarmupFailed, error.what());
    }
}

} // namespace

namespace mano::inference {

bool device_lost(mano_inference &inference) {
    if (!inference.gpu || !inference.gpu->lost()) {
        return false;
    }

    if (!inference.gpu_lost_reported) {
        inference.gpu_lost_reported = true;

        log_record(mano_log_level::Error, mano_log_stage::DeviceLost);
    }

    return true;
}

std::size_t prepare_device(mano_inference &inference, std::int32_t gpu_layers) {
    const std::optional<gpu::vram> probed = gpu::probe_vram();

    if (gpu_layers != 0) {
        try {
            inference.gpu = std::make_unique<gpu::device>();
        } catch (const std::exception &error) {
            log_record(mano_log_level::Warning, mano_log_stage::GpuAttachError,
                       error.what());
        }
    }

    std::size_t budget = probed ? gpu::vram_usable(*probed) : 0;

    if (!probed && inference.gpu) {
        const std::size_t total = inference.gpu->adapter_total_bytes();

        budget = total > gpu::reserve_bytes ? total - gpu::reserve_bytes : 0;
    }

    log_record(mano_log_level::Info, mano_log_stage::VramBudget,
               static_cast<std::int64_t>(budget));

    return budget;
}

} // namespace mano::inference

void mano_inference_set_log(mano_log_callback callback, void *userdata) {
    mano::inference::set_log_callback(callback, userdata);
}

mano_inference *mano_inference_create(const char *backbone_path,
                                      const char *mmproj_path,
                                      std::int32_t gpu_layers,
                                      bool (*cancelled)(void *userdata),
                                      void *cancelled_userdata) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (backbone_path == nullptr || mmproj_path == nullptr) {
            mano::inference::log_record(mano_log_level::Error,
                                        mano_log_stage::ModelPathMissing);

            return nullptr;
        }

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::BackboneLoading,
                                    backbone_path);

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::MmprojLoading, mmproj_path);

        auto inference = std::make_unique<mano_inference>();

        inference->tts = std::make_unique<mano::inference::tts::synthesizer>(
            backbone_path, mmproj_path);

        mano::inference::check_cancelled();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::WeightsLoaded);

        const std::size_t budget =
            mano::inference::prepare_device(*inference, gpu_layers);

        if (gpu_layers != 0) {
            const bool attached =
                inference->gpu != nullptr && budget != 0 &&
                inference->tts->gpu_attach(*inference->gpu, budget);

            if (attached) {
                const std::size_t used = inference->gpu->allocated_bytes();

                mano::inference::log_record(
                    mano_log_level::Info, mano_log_stage::GpuAttached,
                    static_cast<std::int64_t>(budget > used ? budget - used
                                                            : 0));
            } else if (inference->gpu != nullptr) {
                mano::inference::log_record(mano_log_level::Warning,
                                            mano_log_stage::GpuAttachFailed);
            }
        }

        inference->vram_budget = budget;
        mano::inference::check_cancelled();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::WarmingUp);

        warmup(*inference, cancelled, cancelled_userdata);
        mano::inference::check_cancelled();

        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::SpeechModelReady);

        return inference.release();
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::ModelLoadingCancelled);

        return nullptr;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::ModelLoadingFailed,
                                    error.what());

        return nullptr;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::ModelLoadingFailed);

        return nullptr;
    }
}

void mano_inference_destroy(mano_inference *inference) {
    try {
        delete inference;
    } catch (...) {
    }
}

bool mano_inference_synthesize(mano_inference *inference, const char *text,
                               const char *language, const void *speaker_data,
                               std::size_t speaker_size,
                               bool (*cancelled)(void *userdata),
                               void *cancelled_userdata, float **out_samples,
                               std::size_t *out_frame_count,
                               std::int32_t *out_sample_rate) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (inference == nullptr || inference->tts == nullptr ||
            text == nullptr || text[0] == '\0' || speaker_data == nullptr ||
            speaker_size == 0 || out_samples == nullptr ||
            out_frame_count == nullptr || out_sample_rate == nullptr) {
            return false;
        }

        *out_samples = nullptr;
        *out_frame_count = 0;
        *out_sample_rate = 0;

        if (mano::inference::device_lost(*inference)) {
            return false;
        }

        const mano_inference_speaker *speaker =
            speaker_embedding(*inference, speaker_data, speaker_size, cancelled,
                              cancelled_userdata);

        if (speaker == nullptr) {
            return false;
        }

        const std::int32_t budget = frame_budget(text);

        const mano::inference::tts::synthesis result =
            inference->tts->synthesize(text, language, speaker->embedding, seed,
                                       static_cast<std::uint32_t>(budget),
                                       [cancelled, cancelled_userdata] {
                                           return cancelled != nullptr &&
                                                  cancelled(cancelled_userdata);
                                       });

        if (!result.completed || result.samples.empty()) {
            mano::inference::log_record(
                mano_log_level::Warning,
                result.completed ? mano_log_stage::SynthesisNoSamples
                                 : mano_log_stage::SynthesisBudgetReached);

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
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::SynthesisCancelled);

        return false;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SynthesisFailed,
                                    error.what());

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SynthesisFailed);

        return false;
    }
}

bool mano_inference_synthesize_stream(
    mano_inference *inference, const char *text, const char *language,
    const void *speaker_data, std::size_t speaker_size,
    bool (*cancelled)(void *userdata), void *cancelled_userdata,
    mano_audio_chunk_callback on_chunk, void *chunk_userdata) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (inference == nullptr || inference->tts == nullptr ||
            text == nullptr || text[0] == '\0' || speaker_data == nullptr ||
            speaker_size == 0 || on_chunk == nullptr) {
            return false;
        }

        if (mano::inference::device_lost(*inference)) {
            return false;
        }

        const mano_inference_speaker *speaker =
            speaker_embedding(*inference, speaker_data, speaker_size, cancelled,
                              cancelled_userdata);

        if (speaker == nullptr) {
            return false;
        }

        const std::int32_t budget = frame_budget(text);

        chunk_sink sink{on_chunk, chunk_userdata, 0};

        const bool completed = inference->tts->synthesize_stream(
            text, language, speaker->embedding, seed,
            static_cast<std::uint32_t>(budget),
            [cancelled, cancelled_userdata] {
                return cancelled != nullptr && cancelled(cancelled_userdata);
            },

            [&sink](const float *samples, std::size_t frame_count,
                    std::int32_t sample_rate) {
                chunk_forward(&sink, samples, frame_count, sample_rate);
            });

        if (!completed) {
            mano::inference::log_record(mano_log_level::Warning,
                                        mano_log_stage::SynthesisBudgetReached);

            return false;
        }

        if (sink.frames == 0) {
            mano::inference::log_record(mano_log_level::Warning,
                                        mano_log_stage::SynthesisNoSamples);

            return false;
        }

        return true;
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::SynthesisCancelled);

        return false;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SynthesisFailed,
                                    error.what());

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SynthesisFailed);

        return false;
    }
}

bool mano_inference_prepare_speaker(mano_inference *inference,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *userdata),
                                    void *cancelled_userdata) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (inference == nullptr || inference->tts == nullptr ||
            speaker_data == nullptr || speaker_size == 0) {
            return false;
        }

        if (mano::inference::device_lost(*inference)) {
            return false;
        }

        return speaker_embedding(*inference, speaker_data, speaker_size,
                                 cancelled, cancelled_userdata) != nullptr;
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::SpeakerPrepareCancelled);

        return false;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SpeakerPrepareFailed,
                                    error.what());

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SpeakerPrepareFailed);

        return false;
    }
}

bool mano_inference_extract_speaker(mano_inference *inference,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *userdata),
                                    void *cancelled_userdata,
                                    float **out_embedding,
                                    std::size_t *out_float_count) {
    const mano::inference::cancel_scope scope(cancelled, cancelled_userdata);

    try {
        if (inference == nullptr || inference->tts == nullptr ||
            speaker_data == nullptr || speaker_size == 0 ||
            out_embedding == nullptr || out_float_count == nullptr) {
            return false;
        }

        *out_embedding = nullptr;
        *out_float_count = 0;

        if (mano::inference::device_lost(*inference)) {
            return false;
        }

        const mano_inference_speaker *speaker =
            speaker_embedding(*inference, speaker_data, speaker_size, cancelled,
                              cancelled_userdata);

        if (speaker == nullptr || speaker->embedding.empty()) {
            return false;
        }

        auto *block = static_cast<float *>(
            std::malloc(sizeof(float) * speaker->embedding.size()));

        if (block == nullptr) {
            return false;
        }

        std::memcpy(block, speaker->embedding.data(),
                    sizeof(float) * speaker->embedding.size());

        *out_embedding = block;
        *out_float_count = speaker->embedding.size();
        return true;
    } catch (const mano::inference::cancelled_error &) {
        mano::inference::log_record(mano_log_level::Info,
                                    mano_log_stage::SpeakerExtractCancelled);

        return false;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SpeakerExtractFailed,
                                    error.what());

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SpeakerExtractFailed);

        return false;
    }
}

bool mano_inference_inject_speaker(mano_inference *inference,
                                   const float *embedding,
                                   std::size_t float_count,
                                   const void *speaker_data,
                                   std::size_t speaker_size) {
    try {
        if (inference == nullptr || inference->tts == nullptr ||
            embedding == nullptr || speaker_data == nullptr ||
            speaker_size == 0 ||
            float_count !=
                static_cast<std::size_t>(mano::inference::tts::spk_dim)) {
            return false;
        }

        if (mano::inference::device_lost(*inference)) {
            return false;
        }

        mano_inference_speaker *entry = speaker_reserve(*inference);
        entry->embedding.assign(embedding, embedding + float_count);
        entry->hash = speaker_hash(speaker_data, speaker_size);
        return true;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SpeakerInjectFailed,
                                    error.what());

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Error,
                                    mano_log_stage::SpeakerInjectFailed);

        return false;
    }
}

bool mano_inference_query_vram(std::size_t *out_free, std::size_t *out_total) {
    try {
        const std::optional<mano::inference::gpu::vram> probed =
            mano::inference::gpu::probe_vram();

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
        return false;
    }
}

void mano_inference_free(void *memory) { std::free(memory); }
