#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/inference/model/weights.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/sampler.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/translate/gpu_pipeline.h"

namespace manotete::inference::translate {

inline constexpr std::uint32_t context_tokens = 1024u;
inline constexpr std::uint32_t batch_tokens = 256u;

/** State one loaded translation model owns. The class pimpl holds it so the
    loading and forward passes live in their own translation units while the
    pimpl itself stays defined in a single one. */
struct model_state {
    std::uint32_t vocab_size = 0;
    std::uint32_t n_embd = 0;
    std::uint32_t n_layer = 0;
    std::uint32_t n_head = 0;
    std::uint32_t n_kv_head = 0;
    std::uint32_t head_dim = 0;
    std::uint32_t n_ff = 0;
    std::uint32_t context_size = 0;
    std::uint32_t batch_size = 0;
    float rms_eps = 0.0F;
    float rope_freq_base = 0.0F;
    float sampling_top_p = 0.0F;
    float sampling_temp = 0.0F;
    std::int32_t sampling_top_k = 0;
    ops::packed_weight token_embd{};
    ops::packed_weight output{};
    std::unique_ptr<float[]> output_norm = nullptr;
    std::unique_ptr<model::transformer_block[]> layers = nullptr;
    std::unique_ptr<ops::kv_cache[]> caches = nullptr;
    ops::arena arena;
    std::unique_ptr<unsigned char[]> arena_buffer = nullptr;
    std::unique_ptr<float[]> logits = nullptr;
    std::size_t n_past = 0;
    std::vector<std::uint32_t> cached_tokens;
    gpu_state gpu;
};

void model_release(model_state &state);

void model_load(model_state &state, const std::string &path);

model_view model_device_view(const model_state &state);

ops::sampler_params model_default_params(const model_state &state);

int model_forward(model_state &state, const std::uint32_t *tokens,
                  std::size_t seq);

} // namespace manotete::inference::translate
