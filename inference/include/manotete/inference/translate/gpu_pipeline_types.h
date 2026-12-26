#ifndef MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_TYPES_H
#define MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_TYPES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/weights.h"

namespace manotete::inference::translate {
/// Device buffers of one transformer layer resident on the GPU.
struct layer_state {
    gpu::buffer_id attn_norm = 0;
    gpu::buffer_id attn_q = 0;
    gpu::buffer_id attn_k = 0;
    gpu::buffer_id attn_v = 0;
    gpu::buffer_id attn_output = 0;
    gpu::buffer_id attn_q_norm = 0;
    gpu::buffer_id attn_k_norm = 0;
    gpu::buffer_id ffn_norm = 0;
    gpu::buffer_id ffn_gate = 0;
    gpu::buffer_id ffn_up = 0;
    gpu::buffer_id ffn_down = 0;
    gpu::buffer_id cache = 0;
    gpu::buffer_id v_cache = 0;
    ops::weight_type attn_q_type = ops::weight_type::F32;
    ops::weight_type attn_k_type = ops::weight_type::F32;
    ops::weight_type attn_v_type = ops::weight_type::F32;
    ops::weight_type attn_output_type = ops::weight_type::F32;
    ops::weight_type ffn_gate_type = ops::weight_type::F32;
    ops::weight_type ffn_up_type = ops::weight_type::F32;
    ops::weight_type ffn_down_type = ops::weight_type::F32;
};

/// Device residency of the translation model; the borrowed device must
/// outlive it.
struct gpu_state {
    class gpu::device *device = nullptr;
    std::vector<layer_state> layers;
    std::uint32_t layer_count = 0;
    gpu::buffer_id token_embd = 0;
    gpu::buffer_id output = 0;
    gpu::buffer_id output_norm = 0;
};

struct model_view {
    std::uint32_t n_embd = 0;
    std::uint32_t n_layer = 0;
    std::uint32_t n_head = 0;
    std::uint32_t n_kv_head = 0;
    std::uint32_t head_dim = 0;
    std::uint32_t n_ff = 0;
    std::uint32_t context_size = 0;
    std::uint32_t vocab_size = 0;
    float rms_eps = 0.0F;
    float rope_freq_base = 0.0F;
    const ops::packed_weight *token_embd = nullptr;
    const ops::packed_weight *output = nullptr;
    const float *output_norm = nullptr;
    const model::transformer_block *layers = nullptr;
    ops::kv_cache *caches = nullptr;
    float *logits = nullptr;
};

struct pass_state {
    bool x_on_gpu = false;
    std::uint32_t x_current = 0;
    gpu::buffer_id positions = 0;

    /// Plain attention scores scratch, shared by every layer of one pass.
    gpu::buffer_id scores = 0;

    std::array<gpu::buffer_id, 2> x{};
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_TYPES_H
