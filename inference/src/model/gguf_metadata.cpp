#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/inference/model/gguf_state.h"

namespace manotete::inference::model {
namespace {
constexpr std::uint64_t max_array_elements = 1024ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t max_nesting = 32;
constexpr std::uint64_t min_string_entry_bytes = 8;
constexpr std::uint64_t min_array_entry_bytes = 12;

constexpr std::array<std::uint64_t, 13> scalar_sizes = {
    1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8,
};

gguf_type read_value_type(reader &rd) {
    const auto raw = static_cast<std::int32_t>(gguf_read_u32(rd));

    if (raw < 0 || raw > static_cast<std::int32_t>(gguf_type::Float64)) {
        throw std::runtime_error("gguf: invalid value type");
    }

    return static_cast<gguf_type>(raw);
}

gguf_value value_read(reader &rd, gguf_type type, std::uint32_t depth);

void value_read_strings(reader &rd, gguf_value &value, std::uint64_t count) {
    if (count > rd.remaining / min_string_entry_bytes) {
        throw std::runtime_error("gguf: array length out of range");
    }

    value.strings.resize(static_cast<std::size_t>(count));

    for (std::uint64_t i = 0; i < count; ++i) {
        value.strings.at(static_cast<std::size_t>(i)) = gguf_read_string(rd);
    }
}

void value_read_elements(reader &rd, std::uint32_t depth, gguf_value &value,
                         std::uint64_t count) {
    if (count > rd.remaining / min_array_entry_bytes) {
        throw std::runtime_error("gguf: array length out of range");
    }

    value.elements.resize(static_cast<std::size_t>(count));

    for (std::uint64_t i = 0; i < count; ++i) {
        value.elements.at(static_cast<std::size_t>(i)) =
            value_read(rd, gguf_type::Array, depth + 1);
    }
}

void value_read_packed(reader &rd, gguf_value &value, std::uint64_t count) {
    const std::uint64_t bytes = gguf_mul_u64(
        count, scalar_sizes.at(static_cast<std::size_t>(value.elem_type)));

    if (bytes > rd.remaining) {
        throw std::runtime_error("gguf: array length out of range");
    }

    value.packed.resize(static_cast<std::size_t>(bytes));
    gguf_read_exact(rd, value.packed.data(), bytes);
}

void value_read_array(reader &rd, gguf_value &value, std::uint32_t depth) {
    if (depth >= max_nesting) {
        throw std::runtime_error("gguf: array nesting too deep");
    }

    value.elem_type = read_value_type(rd);
    const std::uint64_t count = gguf_read_u64(rd);

    if (count > max_array_elements) {
        throw std::runtime_error("gguf: array length out of range");
    }

    if (count == 0) {
        return;
    }

    if (value.elem_type == gguf_type::String) {
        value_read_strings(rd, value, count);
    } else if (value.elem_type == gguf_type::Array) {
        value_read_elements(rd, depth, value, count);
    } else {
        value_read_packed(rd, value, count);
    }
}

gguf_value value_read(reader &rd, gguf_type type, std::uint32_t depth) {
    gguf_value value;
    value.type = type;

    if (type == gguf_type::String) {
        value.string = gguf_read_string(rd);
        return value;
    }

    if (type == gguf_type::Array) {
        value_read_array(rd, value, depth);
        return value;
    }

    gguf_read_exact(rd, &value.scalar,
                    scalar_sizes.at(static_cast<std::size_t>(type)));

    return value;
}
} // namespace

const gguf_value *gguf_find_value(const gguf_state &state,
                                  std::string_view key) {
    const auto found = state.kv_index.find(std::string(key));

    if (found == state.kv_index.end()) {
        return nullptr;
    }

    return &state.kvs.at(found->second).value;
}

void gguf_kv_read(gguf_state &state, reader &rd, std::uint64_t count) {
    for (std::uint64_t i = 0; i < count; ++i) {
        std::string key = gguf_read_string(rd);

        if (key.empty()) {
            throw std::runtime_error("gguf: empty metadata key");
        }

        if (state.kv_index.contains(key)) {
            throw std::runtime_error("gguf: duplicate metadata key");
        }

        const gguf_type type = read_value_type(rd);
        kv_entry entry;
        entry.key = std::move(key);
        entry.value = value_read(rd, type, 0);
        const std::size_t index = state.kvs.size();
        state.kvs.push_back(std::move(entry));
        state.kv_index.emplace(state.kvs.back().key, index);
    }
}
} // namespace manotete::inference::model
