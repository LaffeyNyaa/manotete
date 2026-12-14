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
void weight_load(gguf &ctx, std::string_view name, ops::packed_weight &out) {
    const std::optional<std::uint64_t> index = ctx.find_tensor(name);

    if (!index) {
        throw std::runtime_error(std::string("missing tensor ") +
                                 std::string(name));
    }

    const gguf_tensor &tensor = ctx.tensor(*index);

    switch (tensor.type) {
    case static_cast<std::uint32_t>(ggml_type::F32):
        out.type = ops::weight_type::F32;
        break;
    case static_cast<std::uint32_t>(ggml_type::F16):
        out.type = ops::weight_type::F16;
        break;
    case static_cast<std::uint32_t>(ggml_type::Q4_K):
        out.type = ops::weight_type::Q4K;
        break;
    case static_cast<std::uint32_t>(ggml_type::Q6_K):
        out.type = ops::weight_type::Q6K;
        break;
    default:
        throw std::runtime_error(std::string("unsupported tensor type in ") +
                                 std::string(name));
    }

    out.data = nullptr;

    const auto bytes = static_cast<std::size_t>(tensor.byte_size);

    // std::unique_ptr<unsigned char[]> is the owning array form here.
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays)
    auto raw = std::make_unique<unsigned char[]>(bytes);

    try {
        ctx.read_tensor(tensor, raw.get());
    } catch (...) {
        out.data = nullptr;
        throw;
    }

    out.data = raw.release();
}

void weight_destroy(ops::packed_weight &weight) {
    // std::unique_ptr<unsigned char[]> is the owning array form here.
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays)
    const auto owned = std::unique_ptr<unsigned char[]>{
        static_cast<unsigned char *>(weight.data)};

    weight.data = nullptr;
}

std::vector<float> float_load(gguf &ctx, std::string_view name) {
    const std::optional<std::uint64_t> index = ctx.find_tensor(name);

    if (!index) {
        throw std::runtime_error(std::string("missing tensor ") +
                                 std::string(name));
    }

    return ctx.read_tensor_float(ctx.tensor(*index));
}
} // namespace manotete::inference::model
