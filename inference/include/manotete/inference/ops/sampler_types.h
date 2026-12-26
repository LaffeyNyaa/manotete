#ifndef MANOTETE_INFERENCE_OPS_SAMPLER_TYPES_H
#define MANOTETE_INFERENCE_OPS_SAMPLER_TYPES_H

#include <cstddef>
#include <cstdint>

namespace manotete::inference::ops {
/// Configuration of a sampling chain equivalent to the llama.cpp chain of
/// repetition penalty, top-k, top-p, temperature and dist sampling.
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
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_SAMPLER_TYPES_H
