#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "mano/inference/cancel.h"
#include "mano/inference/gpu/device.h"
#include "mano/inference/text/tokenizer.h"
#include "mano/inference/translate/translator.h"
#include "mano/inference/tts/synthesizer.h"

namespace mano::inference {

inline constexpr std::size_t speaker_cache_size = 16;

inline constexpr std::size_t translation_compute_bytes =
    static_cast<std::size_t>(128) * 1024 * 1024;

} // namespace mano::inference

struct mano_inference_speaker {
    std::uint64_t hash = 0;
    std::vector<float> embedding;
};

/**
 * One inference session. The device is declared first so it is destroyed last
 * and always outlives the models that borrow it.
 */
struct mano_inference {
    std::unique_ptr<mano::inference::gpu::device> gpu;
    std::unique_ptr<mano::inference::tts::synthesizer> tts;
    std::unique_ptr<mano::inference::translate::translator> translation;
    std::unique_ptr<mano::inference::text::tokenizer> translation_tokenizer;
    std::size_t vram_budget = 0;
    bool gpu_lost_reported = false;

    std::vector<mano_inference_speaker> speakers =
        std::vector<mano_inference_speaker>(
            mano::inference::speaker_cache_size);

    std::size_t speaker_cursor = 0;
    std::mutex speaker_mutex;
};

namespace mano::inference {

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
bool device_lost(mano_inference &inference);

/** Encodes the samples on a cache miss and returns a copy of the voice print,
    which stays valid for the caller even when another call reuses its slot. */
std::optional<std::vector<float>>
speaker_embedding(mano_inference &inference, const void *speaker_data,
                  std::size_t speaker_size, bool (*cancelled)(void *userdata),
                  void *cancelled_userdata);

/** Stores an already computed voice print under the hash of its samples. */
void speaker_inject(mano_inference &inference, const float *embedding,
                    std::size_t float_count, const void *speaker_data,
                    std::size_t speaker_size);

/** Translation layers that fit beside what the session already holds. */
std::uint32_t translation_plan(const mano_inference &inference,
                               const translate::translator &model);

/** Builds the session device and returns the bytes the models may claim. */
std::size_t prepare_device(mano_inference &inference, std::int32_t gpu_layers);

} // namespace mano::inference
