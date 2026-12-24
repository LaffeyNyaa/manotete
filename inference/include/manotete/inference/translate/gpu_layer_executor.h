#ifndef MANOTETE_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_H
#define MANOTETE_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"
#include "manotete/inference/translate/gpu_pipeline.h"

namespace manotete::inference::translate {
/// Resident buffers of one token-embedding gather pass.
struct gather_buffers {
    gpu::buffer_id token_embd = 0;
    gpu::buffer_id tokens = 0;
    gpu::buffer_id out = 0;
};

/// Resident buffers of the final normalisation and projection stage.
struct output_buffers {
    gpu::buffer_id norm = 0;
    gpu::buffer_id projection = 0;
};

/// Runs the GPU kernels of one forward pass against the carried pass state.
class gpu_layer_executor {
  public:
    /// @param device Device the kernels dispatch onto; must outlive the
    /// executor.
    /// @param model Model dimensions and weights of the pass.
    /// @param pass Carried pass state the executor reads and updates.
    gpu_layer_executor(gpu::device &device, const model_view &model,
                       pass_state &pass);

    /// Embeds the input tokens and positions and uploads the carried state.
    /// @param token_embd Resident token embedding buffer.
    /// @param rows Number of input rows.
    /// @param tokens Input token ids.
    /// @param n_past Token position offset of the first row.
    /// @throws Any exception from the GPU device.
    void prepare_input(gpu::buffer_id token_embd, std::uint32_t rows,
                       const std::uint32_t *tokens, std::size_t n_past);

    /// Uploads the host carried state when the pass is not already on the GPU.
    /// @param rows Number of rows in `x`.
    /// @param x Host carried state.
    /// @throws Any exception from the GPU device.
    void upload_carried(std::uint32_t rows, float *x);

    /// Normalises the last row, projects it to logits and downloads them.
    /// @param buffers Resident final norm and output projection buffers.
    /// @param rows Number of rows in `x`.
    /// @param x Host carried state.
    /// @throws Any exception from the GPU device.
    void output_stage(const output_buffers &buffers, std::uint32_t rows,
                      float *x);

    /// @param gpu_layer Resident buffers of the decoder block.
    /// @param rows Number of input rows.
    /// @return The normalised query, key and rotated value buffers.
    /// @throws Any exception from the GPU device.
    [[nodiscard]] attention_projection
    attention_project(const layer_state &gpu_layer, std::uint32_t rows);

    /// @param gpu_layer Resident buffers of the decoder block.
    /// @param location Layer index and row count.
    /// @param projected Buffers produced by `attention_project`.
    /// @throws std::runtime_error when the scores exceed the compute budget,
    ///         or any exception from the GPU device.
    void attention_mix(const layer_state &gpu_layer, const mix_launch &location,
                       const attention_projection &projected);

    /// @param gpu_layer Resident buffers of the decoder block.
    /// @param rows Number of input rows.
    /// @throws Any exception from the GPU device.
    void ffn_stage(const layer_state &gpu_layer, std::uint32_t rows);

  private:
    /// @throws std::bad_alloc or any exception from the GPU device.
    [[nodiscard]] gpu::buffer_id alloc_rows(std::uint32_t rows,
                                            std::uint32_t dim);

    /// @throws std::bad_alloc or any exception from the GPU device.
    [[nodiscard]] gpu::buffer_id x_slot(std::uint32_t slot, std::uint32_t rows,
                                        std::uint32_t n_embd);

    void gather(const gather_buffers &buffers, std::uint32_t rows);

    void norm(gpu::buffer_id x, gpu::buffer_id weight, gpu::buffer_id out,
              const norm_launch &shape);

    void matmul(gpu::buffer_id x, gpu::buffer_id weights, ops::weight_type type,
                const matmul_shape &shape, gpu::buffer_id result);

    void split_heads(gpu::buffer_id src, gpu::buffer_id dst,
                     const head_geometry &geometry);

    void merge_heads(gpu::buffer_id src, gpu::buffer_id dst,
                     const head_geometry &geometry);

    void rope(gpu::buffer_id x, const head_geometry &geometry,
              float theta_scale);

    void add(gpu::buffer_id a, gpu::buffer_id b,
             const elementwise_write &target);

    void swiglu(gpu::buffer_id gate, gpu::buffer_id up,
                const elementwise_write &target);

    void commit_residual(std::uint32_t rows, std::uint32_t n_embd,
                         gpu::buffer_id delta);

    gpu::device *device_;
    const model_view *model_;
    pass_state *pass_;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_H
