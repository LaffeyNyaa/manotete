#ifndef MANOTETE_INFERENCE_TRANSLATE_MODEL_STATE_H
#define MANOTETE_INFERENCE_TRANSLATE_MODEL_STATE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "manotete/inference/ops/sampler.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

namespace manotete::inference::gpu {
class device;
}

namespace manotete::inference::translate {
inline constexpr std::uint32_t context_tokens = 1024U;
inline constexpr std::uint32_t batch_tokens = 256U;

/// State one loaded translation model owns. The class pimpl holds it so the
/// loading and forward passes live in one translation unit while the pimpl
/// itself stays defined in exactly one place.
class model_state {
  public:
    model_state();
    ~model_state();

    model_state(const model_state &) = delete;
    model_state(model_state &&) = delete;
    model_state &operator=(const model_state &) = delete;
    model_state &operator=(model_state &&) = delete;

    /// Releases all weights, caches and device buffers owned by the model.
    void release();

    /// The path reaches the C open call unchanged, so the view must be
    /// NUL-terminated: only views of whole strings or literals are usable.
    /// @throws std::runtime_error on IO or format errors, std::invalid_argument
    /// on invalid dimensions, or manotete::inference::cancelled_error.
    void load(std::string_view path);

    /// @return A borrowed view of the model's dimensions and weights.
    [[nodiscard]] model_view device_view();

    /// @return Sampling parameters derived from the model's metadata.
    [[nodiscard]] ops::sampler_params default_params() const;

    /// @param tokens Input token ids.
    /// @param seq Number of tokens to run.
    /// @return 0 on success, or a negative error code.
    int forward(const std::uint32_t *tokens, std::size_t seq);

    /// Teacher forces a prompt after the longest KV prefix shared with the
    /// previous prompt, so a repeated instruction block is not run again.
    /// @param tokens Prompt token ids.
    /// @throws std::runtime_error when a forward pass fails.
    void prefill_prompt(std::span<const std::uint32_t> tokens);

    [[nodiscard]] std::uint32_t vocab_size() const;
    [[nodiscard]] std::uint32_t context_size() const;
    [[nodiscard]] const float *logits() const;
    [[nodiscard]] gpu_state &gpu();
    [[nodiscard]] const gpu_state &gpu() const;

    /// @param device Device to upload onto; must outlive the model.
    /// @param requested_layers Upper bound on resident layers.
    /// @return How many layers became resident.
    /// @throws manotete::inference::cancelled_error or any exception from the
    /// GPU device.
    std::uint32_t attach_gpu(gpu::device &device,
                             std::uint32_t requested_layers);

    void detach_gpu();
    [[nodiscard]] std::size_t gpu_fixed_bytes() const;

    [[nodiscard]] std::size_t gpu_plan_layers(std::size_t budget_bytes,
                                              std::size_t *out_bytes) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_MODEL_STATE_H
