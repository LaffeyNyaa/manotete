#ifndef MANO_INFERENCE_OPS_SAMPLER_TYPES_H
#define MANO_INFERENCE_OPS_SAMPLER_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// The configuration of a sampling chain equivalent to the llama.cpp chain of
/// repetition penalty, top-k, top-p, temperature and distribution sampling.
typedef struct mano_sampler_params {
    uint32_t vocab_size;
    int32_t penalty_last_n;
    float penalty_repeat;
    float penalty_freq;
    float penalty_present;
    int32_t top_k;
    float top_p;
    size_t top_p_min_keep;
    float temperature;
    uint32_t seed;
} mano_sampler_params_t;

#endif // MANO_INFERENCE_OPS_SAMPLER_TYPES_H
