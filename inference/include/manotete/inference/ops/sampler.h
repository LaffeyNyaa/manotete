#ifndef MANOTETE_INFERENCE_OPS_SAMPLER_H
#define MANOTETE_INFERENCE_OPS_SAMPLER_H

#include <cstdint>
#include <memory>
#include <optional>

#include "manotete/inference/ops/sampler_types.h"

namespace manotete::inference::ops {
/// Applies the llama.cpp stage order: penalties, top-k, top-p, temperature,
/// dist.
class sampler {
  public:
    explicit sampler(const sampler_params &params);
    ~sampler();

    sampler(const sampler &) = delete;
    sampler &operator=(const sampler &) = delete;
    sampler(sampler &&other) noexcept;
    sampler &operator=(sampler &&other) noexcept;

    /// Clears the penalty history and rewinds the generator to the seed.
    void reset();

    void apply(const float *logits);

    /// @return Sampled token, or nullopt before the first apply or when
    /// filtering left no candidate.
    [[nodiscard]] std::optional<std::int32_t> token() const;

    /// Feeds a produced token back into the repetition penalty history.
    void accept(std::int32_t token);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_SAMPLER_H
