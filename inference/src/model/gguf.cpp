#include "manotete/inference/model/gguf.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf_state.h"

namespace manotete::inference::model {
namespace {
/// Block layout of one GGML type, as the container's index table records it.
struct type_entry {
    std::uint64_t block_elements;
    std::uint64_t block_bytes;
};

constexpr std::uint64_t ggml_type_count = 43;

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
} // namespace

struct gguf::impl {
    gguf_state state;

    template <typename value_type>
    static std::optional<value_type> read_scalar(const gguf_state &container,
                                                 std::string_view key,
                                                 gguf_type type) {
        const gguf_value *value = container.find_value(key);

        if (value == nullptr || value->type != type) {
            return std::nullopt;
        }

        value_type out{};
        memcpy(&out, &value->scalar, sizeof(out));
        return out;
    }

    template <typename value_type>
    static std::optional<std::vector<value_type>>
    read_array(const gguf_state &container, std::string_view key,
               gguf_type elem_type) {
        const gguf_value *value = container.find_value(key);

        if (value == nullptr || value->type != gguf_type::Array ||
            value->elem_type != elem_type ||
            value->packed.size() % sizeof(value_type) != 0) {
            return std::nullopt;
        }

        std::vector<value_type> out(value->packed.size() / sizeof(value_type));

        if (!out.empty()) {
            memcpy(out.data(), value->packed.data(),
                   sizeof(value_type) * out.size());
        }

        return out;
    }
};

gguf::gguf(std::string_view path) : impl_(std::make_unique<impl>()) {
    impl_->state.open(path);
}

gguf::~gguf() = default;

std::optional<std::uint32_t> gguf::get_u32(std::string_view key) const {
    return impl::read_scalar<std::uint32_t>(impl_->state, key,
                                            gguf_type::Uint32);
}

std::optional<std::uint64_t> gguf::get_u64(std::string_view key) const {
    return impl::read_scalar<std::uint64_t>(impl_->state, key,
                                            gguf_type::Uint64);
}

std::optional<std::int32_t> gguf::get_i32(std::string_view key) const {
    return impl::read_scalar<std::int32_t>(impl_->state, key, gguf_type::Int32);
}

std::optional<std::int64_t> gguf::get_i64(std::string_view key) const {
    return impl::read_scalar<std::int64_t>(impl_->state, key, gguf_type::Int64);
}

std::optional<float> gguf::get_f32(std::string_view key) const {
    return impl::read_scalar<float>(impl_->state, key, gguf_type::Float32);
}

std::optional<double> gguf::get_f64(std::string_view key) const {
    return impl::read_scalar<double>(impl_->state, key, gguf_type::Float64);
}

std::optional<bool> gguf::get_bool(std::string_view key) const {
    const gguf_value *value = impl_->state.find_value(key);

    if (value == nullptr || value->type != gguf_type::Bool) {
        return std::nullopt;
    }

    // The tagged scalar of the file format.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
    return value->scalar.boolean != 0;
}

std::optional<std::string_view> gguf::get_string(std::string_view key) const {
    const gguf_value *value = impl_->state.find_value(key);

    if (value == nullptr || value->type != gguf_type::String) {
        return std::nullopt;
    }

    return std::string_view(value->string);
}

std::optional<std::vector<std::string_view>>
gguf::get_string_array(std::string_view key) const {
    const gguf_value *value = impl_->state.find_value(key);

    if (value == nullptr || value->type != gguf_type::Array ||
        value->elem_type != gguf_type::String) {
        return std::nullopt;
    }

    std::vector<std::string_view> out;
    out.reserve(value->strings.size());

    for (const std::string &entry : value->strings) {
        out.emplace_back(entry);
    }

    return out;
}

std::optional<std::vector<std::int32_t>>
gguf::get_i32_array(std::string_view key) const {
    return impl::read_array<std::int32_t>(impl_->state, key, gguf_type::Int32);
}

std::optional<std::vector<float>>
gguf::get_f32_array(std::string_view key) const {
    return impl::read_array<float>(impl_->state, key, gguf_type::Float32);
}

/// @throws std::out_of_range on failure.
const gguf_tensor &gguf::tensor(std::uint64_t index) const {
    if (index >= impl_->state.tensors().size()) {
        throw std::out_of_range("gguf: tensor index out of range");
    }

    return impl_->state.tensors().at(static_cast<std::size_t>(index));
}

std::optional<std::uint64_t> gguf::find_tensor(std::string_view name) const {
    return impl_->state.find_tensor(name);
}

void gguf::read_tensor(const gguf_tensor &tensor, void *buffer) const {
    impl_->state.read_tensor(tensor, buffer);
}

std::vector<float> gguf::read_tensor_float(const gguf_tensor &tensor) const {
    return impl_->state.read_tensor_float(tensor);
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
