#include "manotete/inference/model/gguf.h"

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
struct gguf::impl {
    gguf_state state;
};

namespace {
template <typename T>
std::optional<T> read_scalar(const gguf_state &state, std::string_view key,
                             gguf_type type) {
    const gguf_value *value = gguf_find_value(state, key);

    if (value == nullptr || value->type != type) {
        return std::nullopt;
    }

    T out{};
    memcpy(&out, &value->scalar, sizeof(out));
    return out;
}

template <typename T>
std::optional<std::vector<T>>
read_array(const gguf_state &state, std::string_view key, gguf_type elem_type) {
    const gguf_value *value = gguf_find_value(state, key);

    if (value == nullptr || value->type != gguf_type::Array ||
        value->elem_type != elem_type ||
        value->packed.size() % sizeof(T) != 0) {
        return std::nullopt;
    }

    std::vector<T> out(value->packed.size() / sizeof(T));

    if (!out.empty()) {
        memcpy(out.data(), value->packed.data(), sizeof(T) * out.size());
    }

    return out;
}
} // namespace

gguf::gguf(std::string_view path) : impl_(std::make_unique<impl>()) {
    gguf_open(impl_->state, path);
}

gguf::~gguf() = default;

std::optional<std::uint32_t> gguf::get_u32(std::string_view key) const {
    return read_scalar<std::uint32_t>(impl_->state, key, gguf_type::Uint32);
}

std::optional<std::uint64_t> gguf::get_u64(std::string_view key) const {
    return read_scalar<std::uint64_t>(impl_->state, key, gguf_type::Uint64);
}

std::optional<std::int32_t> gguf::get_i32(std::string_view key) const {
    return read_scalar<std::int32_t>(impl_->state, key, gguf_type::Int32);
}

std::optional<std::int64_t> gguf::get_i64(std::string_view key) const {
    return read_scalar<std::int64_t>(impl_->state, key, gguf_type::Int64);
}

std::optional<float> gguf::get_f32(std::string_view key) const {
    return read_scalar<float>(impl_->state, key, gguf_type::Float32);
}

std::optional<double> gguf::get_f64(std::string_view key) const {
    return read_scalar<double>(impl_->state, key, gguf_type::Float64);
}

std::optional<bool> gguf::get_bool(std::string_view key) const {
    const gguf_value *value = gguf_find_value(impl_->state, key);

    if (value == nullptr || value->type != gguf_type::Bool) {
        return std::nullopt;
    }

    // The tagged scalar of the file format.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
    return value->scalar.boolean != 0;
}

std::optional<std::string_view> gguf::get_string(std::string_view key) const {
    const gguf_value *value = gguf_find_value(impl_->state, key);

    if (value == nullptr || value->type != gguf_type::String) {
        return std::nullopt;
    }

    return std::string_view(value->string);
}

std::optional<std::vector<std::string_view>>
gguf::get_string_array(std::string_view key) const {
    const gguf_value *value = gguf_find_value(impl_->state, key);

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
    return read_array<std::int32_t>(impl_->state, key, gguf_type::Int32);
}

std::optional<std::vector<float>>
gguf::get_f32_array(std::string_view key) const {
    return read_array<float>(impl_->state, key, gguf_type::Float32);
}

const gguf_tensor &gguf::tensor(std::uint64_t index) const {
    if (index >= impl_->state.tensors.size()) {
        throw std::out_of_range("gguf: tensor index out of range");
    }

    return impl_->state.tensors.at(static_cast<std::size_t>(index));
}

std::optional<std::uint64_t> gguf::find_tensor(std::string_view name) const {
    const auto found = impl_->state.tensor_index.find(std::string(name));

    if (found == impl_->state.tensor_index.end()) {
        return std::nullopt;
    }

    return found->second;
}

void gguf::read_tensor(const gguf_tensor &tensor, void *buffer) const {
    gguf_read_tensor(impl_->state, tensor, buffer);
}

std::vector<float> gguf::read_tensor_float(const gguf_tensor &tensor) const {
    return gguf_read_tensor_float(impl_->state, tensor);
}
} // namespace manotete::inference::model
