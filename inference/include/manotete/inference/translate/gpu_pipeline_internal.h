#pragma once

#include <cstddef>
#include <cstdint>

#include "manotete/inference/translate/gpu_pipeline.h"

namespace manotete::inference::translate {

/** The stage results `begin`, `layer` and `end` return: continue on the device,
    hand the stage back to the host, or report a failure. */
inline constexpr int ok = 0;

inline constexpr int fallback = 1;
inline constexpr int error = -1;

/** The workgroup count a flat kernel needs for `count` elements. */
std::uint32_t groups(std::uint32_t count);

/** Device bytes the key and value caches of one layer take. */
std::size_t kv_cache_bytes(const model_view &model);

/** Creates a buffer and uploads its contents, dropping the buffer again when
    the upload throws. */
gpu::buffer_id push_buffer(gpu::device &device, const void *data,
                           std::size_t bytes, gpu::buffer_kind kind);

/** Uploads one transformer block and records the formats it was given. */
void upload_block(gpu_state &state, const model_view &model,
                  std::uint32_t index);

void norm(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weight,
          gpu::buffer_id out, std::uint32_t rows, std::uint32_t dim, float eps,
          std::uint32_t src_off);

void matmul(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weights,
            ops::weight_type type, std::uint32_t rows, std::uint32_t in_dim,
            std::uint32_t out_dim, gpu::buffer_id out);

void split_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t rows, std::uint32_t head_dim,
                 std::uint32_t heads);

void merge_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t rows, std::uint32_t head_dim,
                 std::uint32_t heads);

void rope(gpu::device &device, gpu::buffer_id x, gpu::buffer_id positions,
          std::uint32_t rows, std::uint32_t head_dim, std::uint32_t heads,
          float theta_scale);

void add(gpu::device &device, gpu::buffer_id a, gpu::buffer_id b,
         gpu::buffer_id out, std::uint32_t count);

void swiglu(gpu::device &device, gpu::buffer_id gate, gpu::buffer_id up,
            gpu::buffer_id out, std::uint32_t count);

/** The carried state buffer of a ping-pong slot, allocated on first use. */
gpu::buffer_id x_slot(gpu::device &device, pass_state &pass, std::uint32_t slot,
                      std::uint32_t rows, std::uint32_t n_embd);

/** The buffers the projection half hands the mix half: the normalised query
    and key the gather reads, and the rotated key and value to append. */
struct attention_projection {
    gpu::buffer_id qn = 0;
    gpu::buffer_id kn = 0;
    gpu::buffer_id v = 0;
};

/** The projection half of a layer, which produces the buffers the mix stage
    gathers with. */
attention_projection attention_project(gpu::device &device,
                                       const model_view &model,
                                       pass_state &pass,
                                       const layer_state &gpu_layer,
                                       std::uint32_t rows);

/** The cache append, attention and output projection that add the layer's
    attention delta onto the carried state. */
void attention_mix(gpu::device &device, const model_view &model,
                   pass_state &pass, const layer_state &gpu_layer,
                   std::uint32_t index, std::uint32_t rows,
                   const attention_projection &projected);

/** The feed-forward half of a layer, which adds its delta onto the carried
    state. */
void ffn_stage(gpu::device &device, const model_view &model, pass_state &pass,
               const layer_state &gpu_layer, std::uint32_t rows);

} // namespace manotete::inference::translate
