#ifndef MANOTETE_INFERENCE_MODEL_WEIGHTS_H
#define MANOTETE_INFERENCE_MODEL_WEIGHTS_H

#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights_types.h"
#include "manotete/inference/ops/weights.h"

namespace manotete::inference::model {
/// Loads tensor payloads out of a parsed GGUF container.
class weight_loader {
  public:
    /// @param ctx Parsed container to read from.
    /// @param name Tensor name.
    /// @return The loaded weight in its stored form.
    /// @throws std::runtime_error on a missing or unsupported tensor, or
    /// manotete::inference::cancelled_error.
    [[nodiscard]] static ops::packed_weight load(const gguf &ctx,
                                                 std::string_view name);

    /// @param ctx Parsed container to read from.
    /// @param name Tensor name.
    /// @return The dequantized single precision values.
    /// @throws std::runtime_error on a missing or unsupported tensor, or
    /// manotete::inference::cancelled_error.
    [[nodiscard]] static std::vector<float> load_float(const gguf &ctx,
                                                       std::string_view name);
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_WEIGHTS_H
