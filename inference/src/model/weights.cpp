#include "manotete/inference/model/weights.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/ops/weights.h"

namespace manotete::inference::model {
ops::packed_weight weight_loader::load(const gguf &ctx, std::string_view name) {
    const std::optional<std::uint64_t> index = ctx.find_tensor(name);

    if (!index) {
        throw std::runtime_error(std::string("missing tensor ") +
                                 std::string(name));
    }

    const gguf_tensor &tensor = ctx.tensor(*index);
    ops::weight_type type = ops::weight_type::F32;

    switch (tensor.type) {
    case static_cast<std::uint32_t>(ggml_type::F32):
        type = ops::weight_type::F32;
        break;
    case static_cast<std::uint32_t>(ggml_type::F16):
        type = ops::weight_type::F16;
        break;
    case static_cast<std::uint32_t>(ggml_type::Q4_K):
        type = ops::weight_type::Q4K;
        break;
    case static_cast<std::uint32_t>(ggml_type::Q6_K):
        type = ops::weight_type::Q6K;
        break;
    default:
        throw std::runtime_error(std::string("unsupported tensor type in ") +
                                 std::string(name));
    }

    const auto bytes = static_cast<std::size_t>(tensor.byte_size);

    // std::unique_ptr<unsigned char[]> is the owning array form here.
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays)
    auto raw = std::make_unique<unsigned char[]>(bytes);

    ctx.read_tensor(tensor, raw.get());

    ops::packed_weight weight;
    weight.reset(raw.release(), type);
    return weight;
}

std::vector<float> weight_loader::load_float(const gguf &ctx,
                                             std::string_view name) {
    const std::optional<std::uint64_t> index = ctx.find_tensor(name);

    if (!index) {
        throw std::runtime_error(std::string("missing tensor ") +
                                 std::string(name));
    }

    return ctx.read_tensor_float(ctx.tensor(*index));
}
} // namespace manotete::inference::model
