#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "manotete/inference/cancel.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/translator.h"
#include "manotete/inference/tts/synthesizer.h"

namespace manotete::inference {

inline constexpr std::size_t speaker_cache_size = 16;

inline constexpr std::size_t translation_compute_bytes =
    static_cast<std::size_t>(128) * 1024 * 1024;

} // namespace manotete::inference

struct manotete_inference_speaker {
    std::uint64_t hash = 0;
    std::vector<float> embedding;
};

/**
 * One inference session. The device is declared first so it is destroyed last
 * and always outlives the models that borrow it.
 */
struct manotete_inference {
    std::unique_ptr<manotete::inference::gpu::device> gpu;
    std::unique_ptr<manotete::inference::tts::synthesizer> tts;
    std::unique_ptr<manotete::inference::translate::translator> translation;
    std::unique_ptr<manotete::inference::text::tokenizer> translation_tokenizer;
    std::size_t vram_budget = 0;
    bool gpu_lost_reported = false;

    std::vector<manotete_inference_speaker> speakers =
        std::vector<manotete_inference_speaker>(
            manotete::inference::speaker_cache_size);

    std::size_t speaker_cursor = 0;
    std::mutex speaker_mutex;
};

namespace manotete::inference {

/** Keeps the load's cancellation check installed for the whole scope. */
class cancel_scope {
  public:
    explicit cancel_scope(bool (*callback)(void *), void *userdata) {
        set_cancel_callback(callback, userdata);
    }

    cancel_scope(const cancel_scope &) = delete;
    cancel_scope &operator=(const cancel_scope &) = delete;

    ~cancel_scope() { set_cancel_callback(nullptr, nullptr); }
};

/** Reports a lost device once per session; true means no further work runs. */
bool device_lost(manotete_inference &inference);

/** Encodes the samples on a cache miss and returns a copy of the voice print,
    which stays valid for the caller even when another call reuses its slot. */
std::optional<std::vector<float>>
speaker_embedding(manotete_inference &inference, const void *speaker_data,
                  std::size_t speaker_size, bool (*cancelled)(void *userdata),
                  void *cancelled_userdata);

/** Stores an already computed voice print under the hash of its samples. */
void speaker_inject(manotete_inference &inference, const float *embedding,
                    std::size_t float_count, const void *speaker_data,
                    std::size_t speaker_size);

/** Translation layers that fit beside what the session already holds. */
std::uint32_t translation_plan(const manotete_inference &inference,
                               const translate::translator &model);

/** Builds the session device and returns the bytes the models may claim. */
std::size_t prepare_device(manotete_inference &inference,
                           std::int32_t gpu_layers);

} // namespace manotete::inference
