#ifndef MANOTETE_INFERENCE_OPS_SAMPLER_H
#define MANOTETE_INFERENCE_OPS_SAMPLER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace manotete::inference::ops {
/**
 * Configuration of a sampling chain equivalent to the llama.cpp chain of
 * repetition penalty, top-k, top-p, temperature and dist sampling.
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

/**
 * Applies the llama.cpp stage order: penalties, top-k, top-p, temperature,
 * dist.
 */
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

    void apply(const float *logits);

    /** nullopt before the first apply, or when the filtering stages left the
        chain with no candidate to select. */
    [[nodiscard]] std::optional<std::int32_t> token() const;

    /** Feeds a produced token back into the repetition penalty history. */
    void accept(std::int32_t token);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_SAMPLER_H
