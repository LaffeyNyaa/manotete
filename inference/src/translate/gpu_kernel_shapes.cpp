#include "manotete/inference/translate/gpu_kernel_shapes.h"

#include <cstddef>
#include <cstdint>

namespace manotete::inference::translate {
std::uint32_t groups(std::uint32_t count) { return (count + 63U) / 64U; }

std::size_t kv_cache_bytes(const model_view &model) {
    return static_cast<std::size_t>(model.n_kv_head) * model.head_dim *
           model.context_size * sizeof(float);
}
} // namespace manotete::inference::translate
