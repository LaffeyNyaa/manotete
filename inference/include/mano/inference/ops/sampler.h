#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace mano::inference::ops {

/**
 * Configuration of a sampling chain equivalent to the llama.cpp chain of
 * repetition penalty, top-k, top-p, temperature and dist sampling. A value of
 * zero or one in the disabling position skips the respective stage.
 */
struct sampler_params {
    std::uint32_t vocab_size;
    std::int32_t penalty_last_n;
    float penalty_repeat;
    float penalty_freq;
    float penalty_present;
    std::int32_t top_k;
    float top_p;
    std::size_t top_p_min_keep;
    float temperature;
    std::uint32_t seed;
};

/** Sampling chain with reproducible pseudo random state. */
class sampler {
  public:
    explicit sampler(const sampler_params &params);
    ~sampler();

    sampler(const sampler &) = delete;
    sampler &operator=(const sampler &) = delete;
    sampler(sampler &&other) noexcept;
    sampler &operator=(sampler &&other) noexcept;

    /** Clears the penalty history and rewinds the generator to the seed. */
    void reset();

    /** Applies the chain to one row of vocab_size logits. */
    void apply(const float *logits);

    /** Token chosen by the last apply call, or -1 before the first apply. */
    std::int32_t token() const;

    /** Feeds a produced token back into the repetition penalty history. */
    void accept(std::int32_t token);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::inference::ops
