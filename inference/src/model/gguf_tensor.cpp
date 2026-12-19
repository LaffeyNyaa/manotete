#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "manotete/inference/cancel.h"
#include "manotete/inference/model/gguf_state.h"
#include "manotete/inference/ops/quant.h"

namespace manotete::inference::model {
namespace {
constexpr std::uint64_t max_dims = 4;
constexpr std::uint64_t ggml_type_count = 43;
constexpr std::uint64_t chunk_size = 1ULL << 20ULL;
constexpr std::uint64_t tensor_cancel_stride = 64;
constexpr std::uint64_t chunk_cancel_stride = 8;

struct type_entry {
    std::uint64_t block_elements;
    std::uint64_t block_bytes;
};

// Indexed by ggml_type, in numeric order. Entries whose block size is zero
// mark types without a known block layout.
constexpr std::array<type_entry, ggml_type_count> type_table =
    std::to_array<type_entry>({
        {.block_elements = 1, .block_bytes = 4},
        {.block_elements = 1, .block_bytes = 2},
        {.block_elements = 32, .block_bytes = 18},
        {.block_elements = 32, .block_bytes = 20},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 32, .block_bytes = 22},
        {.block_elements = 32, .block_bytes = 24},
        {.block_elements = 32, .block_bytes = 34},
        {.block_elements = 32, .block_bytes = 36},
        {.block_elements = 256, .block_bytes = 84},
        {.block_elements = 256, .block_bytes = 110},
        {.block_elements = 256, .block_bytes = 144},
        {.block_elements = 256, .block_bytes = 176},
        {.block_elements = 256, .block_bytes = 210},
        {.block_elements = 256, .block_bytes = 292},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 1, .block_bytes = 1},
        {.block_elements = 1, .block_bytes = 2},
        {.block_elements = 1, .block_bytes = 4},
        {.block_elements = 1, .block_bytes = 8},
        {.block_elements = 1, .block_bytes = 8},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 1, .block_bytes = 2},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 256, .block_bytes = 54},
        {.block_elements = 256, .block_bytes = 66},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 0, .block_bytes = 0},
        {.block_elements = 32, .block_bytes = 17},
        {.block_elements = 64, .block_bytes = 36},
        {.block_elements = 128, .block_bytes = 18},
        {.block_elements = 64, .block_bytes = 18},
    });

static_assert(static_cast<std::size_t>(ggml_type::Q2_0) < ggml_type_count,
              "ggml type table does not cover every declared type");

/// The container window a tensor's data range is checked against, bundled so a
/// swapped offset and size cannot compile.
struct tensor_bounds {
    std::uint64_t data_offset;
    std::uint64_t file_size;
};

std::uint64_t tensor_data_start(const tensor_bounds &bounds,
                                const gguf_tensor &tensor) {
    const std::uint64_t absolute_offset =
        gguf_add_u64(bounds.data_offset, tensor.offset);

    if (absolute_offset > bounds.file_size ||
        tensor.byte_size > bounds.file_size - absolute_offset ||
        absolute_offset > static_cast<std::uint64_t>(INT64_MAX)) {
        throw std::runtime_error("gguf: tensor data out of range");
    }

    return absolute_offset;
}
} // namespace

void gguf_tensors_read(gguf_state &state, reader &rd, std::uint64_t count) {
    std::uint64_t expected_offset = 0;

    for (std::uint64_t i = 0; i < count; ++i) {
        if (i % tensor_cancel_stride == 0) {
            check_cancelled();
        }

        gguf_tensor entry;
        entry.name = gguf_read_string(rd);

        if (state.tensor_index.contains(entry.name)) {
            throw std::runtime_error("gguf: duplicate tensor name");
        }

        const std::uint32_t dim_count = gguf_read_u32(rd);

        if (dim_count == 0 || dim_count > max_dims) {
            throw std::runtime_error("gguf: invalid tensor dimension count");
        }

        for (std::uint32_t j = 0; j < max_dims; ++j) {
            entry.dims.at(j) = 1;

            if (j < dim_count) {
                entry.dims.at(j) = gguf_read_u64(rd);
            }
        }

        const auto type_raw = static_cast<std::int32_t>(gguf_read_u32(rd));

        if (type_raw < 0) {
            throw std::runtime_error("gguf: invalid tensor type");
        }

        const std::optional<ggml_type_info> info =
            gguf::tensor_type_info(static_cast<std::uint32_t>(type_raw));

        if (!info) {
            throw std::runtime_error("gguf: unsupported tensor type");
        }

        if (info->block_elements > 1 &&
            entry.dims.at(0) % info->block_elements != 0) {
            throw std::runtime_error("gguf: tensor shape misaligned");
        }

        std::uint64_t element_count = 1;

        for (const std::uint64_t dim : entry.dims) {
            element_count = gguf_mul_u64(element_count, dim);
        }

        const std::uint64_t byte_size = gguf_mul_u64(
            element_count / info->block_elements, info->block_bytes);

        entry.offset = gguf_read_u64(rd);

        if (entry.offset != expected_offset) {
            throw std::runtime_error("gguf: non contiguous tensor data");
        }

        const std::uint64_t padded_size =
            gguf_pad_u64(byte_size, state.alignment);

        entry.dim_count = dim_count;
        entry.type = static_cast<std::uint32_t>(type_raw);
        entry.byte_size = byte_size;
        entry.element_count = element_count;
        expected_offset = gguf_add_u64(expected_offset, padded_size);
        const std::size_t index = state.tensors.size();
        state.tensors.push_back(std::move(entry));
        state.tensor_index.emplace(state.tensors.back().name, index);
    }
}

void gguf_read_tensor(const gguf_state &state, const gguf_tensor &tensor,
                      void *buffer) {
    if (tensor.byte_size == 0) {
        return;
    }

    if (buffer == nullptr) {
        throw std::invalid_argument("gguf: null tensor buffer");
    }

    const tensor_bounds bounds{
        .data_offset = state.data_offset,
        .file_size = state.file_size,
    };

    const std::uint64_t absolute_offset = tensor_data_start(bounds, tensor);

    if (gguf_fseek(state.file.get(), static_cast<std::int64_t>(absolute_offset),
                   SEEK_SET) != 0) {
        throw std::runtime_error("gguf: tensor seek failed");
    }

    reader rd{
        .handle = state.file.get(),
        .remaining = state.file_size - absolute_offset,
    };

    gguf_read_exact(rd, buffer, tensor.byte_size);
}

std::vector<float> gguf_read_tensor_float(const gguf_state &state,
                                          const gguf_tensor &tensor) {
    const std::optional<ggml_type_info> info =
        gguf::tensor_type_info(tensor.type);

    if (!info) {
        throw std::runtime_error("gguf: unsupported tensor type");
    }

    if (tensor.type != static_cast<std::uint32_t>(ggml_type::F32) &&
        tensor.type != static_cast<std::uint32_t>(ggml_type::F16) &&
        tensor.type != static_cast<std::uint32_t>(ggml_type::Q4_K) &&
        tensor.type != static_cast<std::uint32_t>(ggml_type::Q6_K)) {
        throw std::runtime_error("gguf: unsupported tensor type");
    }

    if (tensor.element_count == 0) {
        return {};
    }

    if (tensor.element_count >
        std::numeric_limits<std::uint64_t>::max() / sizeof(float)) {
        throw std::runtime_error("gguf: tensor too large");
    }

    const std::uint64_t chunk_elements =
        chunk_size - (chunk_size % info->block_elements);

    if (chunk_elements == 0) {
        throw std::runtime_error("gguf: tensor block larger than chunk");
    }

    const std::uint64_t chunk_bytes =
        chunk_elements / info->block_elements * info->block_bytes;

    const tensor_bounds bounds{
        .data_offset = state.data_offset,
        .file_size = state.file_size,
    };

    const std::uint64_t absolute_offset = tensor_data_start(bounds, tensor);

    if (gguf_fseek(state.file.get(), static_cast<std::int64_t>(absolute_offset),
                   SEEK_SET) != 0) {
        throw std::runtime_error("gguf: tensor seek failed");
    }

    reader rd{
        .handle = state.file.get(),
        .remaining = state.file_size - absolute_offset,
    };

    std::vector<float> buffer(static_cast<std::size_t>(tensor.element_count));
    std::vector<std::uint8_t> raw(static_cast<std::size_t>(chunk_bytes));

    std::uint64_t done = 0;
    std::uint64_t chunks = 0;

    while (done < tensor.element_count) {
        if (chunks % chunk_cancel_stride == 0) {
            check_cancelled();
        }

        std::uint64_t take =
            std::min(tensor.element_count - done, chunk_elements);

        gguf_read_exact(rd, raw.data(),
                        take / info->block_elements * info->block_bytes);

        float *dst =
            std::next(buffer.data(), static_cast<std::ptrdiff_t>(done));

        int rc = 0;

        switch (tensor.type) {
        case static_cast<std::uint32_t>(ggml_type::F32):
            rc = ops::dequantize_f32(raw.data(), take, dst);
            break;
        case static_cast<std::uint32_t>(ggml_type::F16):
            rc = ops::dequantize_f16(raw.data(), take, dst);
            break;
        case static_cast<std::uint32_t>(ggml_type::Q4_K):
            rc = ops::dequantize_q4_k(raw.data(), take, dst);
            break;
        default:
            rc = ops::dequantize_q6_k(raw.data(), take, dst);
            break;
        }

        if (rc != 0) {
            throw std::runtime_error("gguf: tensor dequantization failed");
        }

        done += take;
        ++chunks;
    }

    return buffer;
}

std::optional<ggml_type_info> gguf::tensor_type_info(std::uint32_t type) {
    if (type >= ggml_type_count) {
        return std::nullopt;
    }

    const type_entry &entry = type_table.at(type);

    if (entry.block_elements == 0) {
        return std::nullopt;
    }

    return ggml_type_info{
        .block_elements = entry.block_elements,
        .block_bytes = entry.block_bytes,
    };
}
} // namespace manotete::inference::model
