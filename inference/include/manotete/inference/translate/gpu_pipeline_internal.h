#ifndef MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_INTERNAL_H
#define MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_INTERNAL_H

#include <cstddef>
#include <cstdint>
#include <span>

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
gpu::buffer_id push_buffer(gpu::device &device, std::span<const std::byte> data,
                           gpu::buffer_kind kind);

/** Uploads one transformer block and records the formats it was given. */
void upload_block(gpu_state &state, const model_view &model,
                  std::uint32_t index);

/** Packed so a norm launch cannot trade its row count or width for the
    epsilon or the source offset feeding the same kernel. */
struct norm_launch {
    std::uint32_t rows;
    std::uint32_t dim;
    float eps;
    std::uint32_t src_off;
};

void norm(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weight,
          gpu::buffer_id out, const norm_launch &shape);

/** Packed so the three extents of a GEMM stay in their own slots. */
struct matmul_shape {
    std::uint32_t rows;
    std::uint32_t in_dim;
    std::uint32_t out_dim;
};

void matmul(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weights,
            ops::weight_type type, const matmul_shape &shape,
            gpu::buffer_id out);

/** Packed so a head kernel can never mistake the row count, the head width
    or the head count for one another. */
struct head_geometry {
    std::uint32_t rows;
    std::uint32_t head_dim;
    std::uint32_t heads;
};

void split_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 const head_geometry &geometry);

void merge_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 const head_geometry &geometry);

void rope(gpu::device &device, gpu::buffer_id x, gpu::buffer_id positions,
          const head_geometry &geometry, float theta_scale);

/** Packed so an elementwise kernel's write target and element count cannot be
    exchanged with each other. */
struct elementwise_write {
    gpu::buffer_id out;
    std::uint32_t count;
};

void add(gpu::device &device, gpu::buffer_id a, gpu::buffer_id b,
         const elementwise_write &target);

void swiglu(gpu::device &device, gpu::buffer_id gate, gpu::buffer_id up,
            const elementwise_write &target);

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

/** Packed so the layer a mix stage touches cannot be taken for its row count.
 */
struct mix_launch {
    std::uint32_t index;
    std::uint32_t rows;
};

/** The cache append, attention and output projection that add the layer's
    attention delta onto the carried state. */
void attention_mix(gpu::device &device, const model_view &model,
                   pass_state &pass, const layer_state &gpu_layer,
                   const mix_launch &location,
                   const attention_projection &projected);

/** The feed-forward half of a layer, which adds its delta onto the carried
    state. */
void ffn_stage(gpu::device &device, const model_view &model, pass_state &pass,
               const layer_state &gpu_layer, std::uint32_t rows);
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_INTERNAL_H
