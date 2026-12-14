#ifndef MANOTETE_INFERENCE_SESSION_H
#define MANOTETE_INFERENCE_SESSION_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/inference/cancel.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/translator.h"

namespace manotete::inference {
inline constexpr std::size_t translation_compute_bytes =
    static_cast<std::size_t>(128) * 1024 * 1024;
} // namespace manotete::inference

/**
 * One inference session. The device is declared first so it is destroyed last
 * and always outlives the models that borrow it.
 */
struct manotete_inference {
    std::unique_ptr<manotete::inference::gpu::device> gpu;
    std::unique_ptr<manotete::inference::translate::translator> translation;
    std::unique_ptr<manotete::inference::text::tokenizer> translation_tokenizer;
    std::size_t vram_budget = 0;
    bool gpu_lost_reported = false;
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
    cancel_scope(cancel_scope &&) = delete;
    cancel_scope &operator=(cancel_scope &&) = delete;

    ~cancel_scope() { set_cancel_callback(nullptr, nullptr); }
};

/** Reports a lost device once per session; true means no further work runs. */
bool device_lost(manotete_inference &inference);

/** Translation layers that fit beside what the session already holds, after
    the renderer reserve that prepare_device kept out of the budget. */
std::uint32_t translation_plan(const manotete_inference &inference,
                               const translate::translator &model);

/** Builds the session device and returns the bytes the model may claim. */
std::size_t prepare_device(manotete_inference &inference,
                           std::int32_t gpu_layers);
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_SESSION_H
