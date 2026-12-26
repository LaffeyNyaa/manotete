#ifndef MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_STATE_H
#define MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_STATE_H

#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

namespace manotete::inference::translate {
/// Owns the GPU residency and stage transitions of a translation pass.
class gpu_pipeline_state {
  public:
    /// @param state Device residency buffers, which must outlive the pipeline.
    /// @param model Model dimensions and weights of the pass.
    gpu_pipeline_state(gpu_state &state, const model_view &model);

    /// @param model Model dimensions and weights.
    /// @return Device bytes the weights and caches outside the layers require.
    [[nodiscard]] static std::size_t fixed_bytes(const model_view &model);

    /// @param model Model dimensions and weights.
    /// @param budget_bytes Maximum weight budget.
    /// @param out_bytes Optional receiver for the weight bytes of the planned
    /// layers.
    /// @return How many layers fit `budget_bytes`.
    [[nodiscard]] static std::size_t plan_layers(const model_view &model,
                                                 std::size_t budget_bytes,
                                                 std::size_t *out_bytes);

    /// Releases every device buffer owned by the model.
    /// @param state Residency buffers to release.
    static void detach(gpu_state &state);

    /// @param device Device to upload onto.
    /// @param requested_layers Upper bound on resident layers.
    /// @return How many layers became resident.
    /// @throws manotete::inference::cancelled_error if cancellation is
    /// requested,
    ///         std::runtime_error on an unsupported norm format, or any
    ///         exception from the GPU device.
    std::uint32_t attach(gpu::device &device, std::uint32_t requested_layers);

    /// @return 0 to continue on the device, 1 to hand the stage to the host, or
    /// a negative value on failure.
    int begin(std::uint32_t rows, const std::uint32_t *tokens,
              std::size_t n_past, pass_state &pass);

    /// Downloads the carried state when it lives on the device.
    int sync_host(std::uint32_t rows, float *x, pass_state &pass);

    /// Runs one resident decoder block on the device.
    int layer(std::uint32_t index, std::uint32_t rows, float *x,
              pass_state &pass);

    /// @return 0 with logits ready, 1 when the host must run the output layer,
    /// or a negative value on failure.
    int end(std::uint32_t rows, float *x, pass_state &pass);

  private:
    /// Creates a buffer and uploads its contents, dropping the buffer again
    /// when the upload throws.
    /// @throws Any exception from the GPU device.
    [[nodiscard]] gpu::buffer_id push_buffer(std::span<const std::byte> data,
                                             gpu::buffer_kind kind) const;

    /// Uploads one transformer block and records the weight formats it was
    /// given.
    /// @throws std::runtime_error or any exception from the GPU device.
    void upload_block(std::uint32_t index);

    void report_stage_failure() const;

    gpu_state *state_;
    const model_view *model_;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GPU_PIPELINE_STATE_H
