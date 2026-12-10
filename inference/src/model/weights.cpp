#include "manotete/inference/model/weights.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "manotete/inference/ops/weights.h"

namespace manotete::inference::model {

void weight_load(gguf &ctx, const char *name, ops::packed_weight &out) {
    const std::optional<std::uint64_t> index = ctx.find_tensor(name);

    if (!index) {
        throw std::runtime_error(std::string("missing tensor ") + name);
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
                                 name);
    }

    out.data = nullptr;

    std::unique_ptr<unsigned char[]> data =
        std::make_unique_for_overwrite<unsigned char[]>(
            static_cast<std::size_t>(tensor.byte_size));

    ctx.read_tensor(tensor, data.get());
    out.data = data.release();
}

void weight_destroy(ops::packed_weight &weight) {
    delete[] static_cast<unsigned char *>(weight.data);
    weight.data = nullptr;
}

std::unique_ptr<float[]> float_load(gguf &ctx, const char *name) {
    const std::optional<std::uint64_t> index = ctx.find_tensor(name);

    if (!index) {
        throw std::runtime_error(std::string("missing tensor ") + name);
    }

    const std::vector<float> values = ctx.read_tensor_float(ctx.tensor(*index));

    std::unique_ptr<float[]> out =
        std::make_unique_for_overwrite<float[]>(values.size());

    std::copy(values.begin(), values.end(), out.get());
    return out;
}

} // namespace manotete::inference::model
