#include "manotete/inference/model/gguf_state.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "manotete/inference/cancel.h"
#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/model/file_closer.h"
#include "manotete/inference/ops/quant.h"

namespace manotete::inference::model {
namespace {
/// The container window a tensor's data range is checked against, bundled so a
/// swapped offset and size cannot compile.
struct tensor_bounds {
    std::uint64_t data_offset;
    std::uint64_t file_size;
};

constexpr std::string_view alignment_key = "general.alignment";
constexpr std::uint64_t default_alignment = 32;
constexpr std::array<char, 4> magic = {'G', 'G', 'U', 'F'};
constexpr std::uint64_t max_string_length = 1024ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t max_array_elements = 1024ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t max_nesting = 32;
constexpr std::uint64_t min_string_entry_bytes = 8;
constexpr std::uint64_t min_array_entry_bytes = 12;

constexpr std::array<std::uint64_t, 13> scalar_sizes = {
    1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8,
};

constexpr std::uint64_t max_dims = 4;
constexpr std::uint64_t chunk_size = 1ULL << 20ULL;
constexpr std::uint64_t tensor_cancel_stride = 64;
constexpr std::uint64_t chunk_cancel_stride = 8;

#ifdef _WIN32
std::wstring gguf_utf16(std::string_view text) {
    const std::string utf8{text};

    const int length =
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);

    if (length <= 0) {
        return {};
    }

    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), length);
    wide.resize(static_cast<std::size_t>(length) - 1);
    return wide;
}
#endif

/// @throws std::runtime_error on failure.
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

std::uint64_t gguf_add_u64(std::uint64_t a, std::uint64_t b) {
    if (a > std::numeric_limits<std::uint64_t>::max() - b) {
        throw std::runtime_error("gguf: size overflow");
    }

    return a + b;
}

std::uint64_t gguf_mul_u64(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        throw std::runtime_error("gguf: size overflow");
    }

    return a * b;
}

std::uint64_t gguf_pad_u64(std::uint64_t value, std::uint64_t alignment) {
    if (value > std::numeric_limits<std::uint64_t>::max() - (alignment - 1)) {
        throw std::runtime_error("gguf: size overflow");
    }

    return (value + alignment - 1) & ~(alignment - 1);
}

struct gguf_state::impl {
    /// Bounded view over the open container; every read shrinks `remaining`.
    struct reader {
        std::FILE *handle = nullptr;
        std::uint64_t remaining = 0;

        /// @throws std::runtime_error on failure.
        void read_exact(void *dst, std::uint64_t size) {
            if (size > remaining) {
                throw std::runtime_error("gguf: read past end of file");
            }

            remaining -= size;

            if (size != 0 && fread(dst, 1, static_cast<std::size_t>(size),
                                   handle) != static_cast<std::size_t>(size)) {
                throw std::runtime_error("gguf: unexpected end of file");
            }
        }

        std::uint32_t read_u32() {
            std::uint32_t value = 0;
            read_exact(&value, sizeof(value));
            return value;
        }

        std::uint64_t read_u64() {
            std::uint64_t value = 0;
            read_exact(&value, sizeof(value));
            return value;
        }

        /// @throws std::runtime_error on failure.
        std::string read_string() {
            const std::uint64_t length = read_u64();

            if (length > max_string_length) {
                throw std::runtime_error("gguf: string length out of range");
            }

            if (length > remaining) {
                throw std::runtime_error(
                    "gguf: string extends past end of file");
            }

            std::string data(static_cast<std::size_t>(length), '\0');
            read_exact(data.data(), length);
            return data;
        }
    };

    std::unique_ptr<std::FILE, file_closer> file;
    std::uint64_t file_size = 0;
    std::uint32_t version = 0;
    std::uint64_t alignment = 0;
    std::uint64_t data_offset = 0;
    std::vector<kv_entry> kvs;
    std::vector<gguf_tensor> tensors;
    std::unordered_map<std::string, std::size_t> kv_index;
    std::unordered_map<std::string, std::size_t> tensor_index;

    /// @throws std::runtime_error on failure.
    static std::uint64_t file_length(std::FILE *handle) {
        if (gguf_fseek(handle, 0, SEEK_END) != 0) {
            throw std::runtime_error("gguf: cannot determine file length");
        }

        const std::int64_t length = gguf_ftell(handle);

        if (length < 0) {
            throw std::runtime_error("gguf: cannot determine file length");
        }

        if (gguf_fseek(handle, 0, SEEK_SET) != 0) {
            throw std::runtime_error("gguf: cannot determine file length");
        }

        return static_cast<std::uint64_t>(length);
    }

    /// @throws std::runtime_error on failure.
    static gguf_type read_value_type(reader &rd) {
        const auto raw = static_cast<std::int32_t>(rd.read_u32());

        if (raw < 0 || raw > static_cast<std::int32_t>(gguf_type::Float64)) {
            throw std::runtime_error("gguf: invalid value type");
        }

        return static_cast<gguf_type>(raw);
    }

    /// @throws std::runtime_error on failure.
    static void value_read_strings(reader &rd, gguf_value &value,
                                   std::uint64_t count) {
        if (count > rd.remaining / min_string_entry_bytes) {
            throw std::runtime_error("gguf: array length out of range");
        }

        value.strings.resize(static_cast<std::size_t>(count));

        for (std::uint64_t i = 0; i < count; ++i) {
            value.strings.at(static_cast<std::size_t>(i)) = rd.read_string();
        }
    }

    static gguf_value value_read(reader &rd, gguf_type type,
                                 std::uint32_t depth);

    /// @throws std::runtime_error on failure.
    static void value_read_elements(reader &rd, std::uint32_t depth,
                                    gguf_value &value, std::uint64_t count) {
        if (count > rd.remaining / min_array_entry_bytes) {
            throw std::runtime_error("gguf: array length out of range");
        }

        value.elements.resize(static_cast<std::size_t>(count));

        for (std::uint64_t i = 0; i < count; ++i) {
            value.elements.at(static_cast<std::size_t>(i)) =
                value_read(rd, gguf_type::Array, depth + 1);
        }
    }

    /// @throws std::runtime_error on failure.
    static void value_read_packed(reader &rd, gguf_value &value,
                                  std::uint64_t count) {
        const std::uint64_t bytes = gguf_mul_u64(
            count, scalar_sizes.at(static_cast<std::size_t>(value.elem_type)));

        if (bytes > rd.remaining) {
            throw std::runtime_error("gguf: array length out of range");
        }

        value.packed.resize(static_cast<std::size_t>(bytes));
        rd.read_exact(value.packed.data(), bytes);
    }

    /// @throws std::runtime_error on failure.
    static void value_read_array(reader &rd, gguf_value &value,
                                 std::uint32_t depth) {
        if (depth >= max_nesting) {
            throw std::runtime_error("gguf: array nesting too deep");
        }

        value.elem_type = read_value_type(rd);
        const std::uint64_t count = rd.read_u64();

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

    /// @throws std::runtime_error on failure.
    void kv_read(reader &rd, std::uint64_t count) {
        for (std::uint64_t i = 0; i < count; ++i) {
            std::string key = rd.read_string();

            if (key.empty()) {
                throw std::runtime_error("gguf: empty metadata key");
            }

            if (kv_index.contains(key)) {
                throw std::runtime_error("gguf: duplicate metadata key");
            }

            const gguf_type type = read_value_type(rd);
            kv_entry entry;
            entry.key = std::move(key);
            entry.value = value_read(rd, type, 0);
            const std::size_t index = kvs.size();
            kvs.push_back(std::move(entry));
            kv_index.emplace(kvs.back().key, index);
        }
    }

    /// @throws std::runtime_error on failure.
    void tensors_read(reader &rd, std::uint64_t count) {
        std::uint64_t expected_offset = 0;

        for (std::uint64_t i = 0; i < count; ++i) {
            if (i % tensor_cancel_stride == 0) {
                cancel_registry::check();
            }

            gguf_tensor entry;
            entry.name = rd.read_string();

            if (tensor_index.contains(entry.name)) {
                throw std::runtime_error("gguf: duplicate tensor name");
            }

            const std::uint32_t dim_count = rd.read_u32();

            if (dim_count == 0 || dim_count > max_dims) {
                throw std::runtime_error(
                    "gguf: invalid tensor dimension count");
            }

            for (std::uint32_t j = 0; j < max_dims; ++j) {
                entry.dims.at(j) = 1;

                if (j < dim_count) {
                    entry.dims.at(j) = rd.read_u64();
                }
            }

            const auto type_raw = static_cast<std::int32_t>(rd.read_u32());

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

            entry.offset = rd.read_u64();

            if (entry.offset != expected_offset) {
                throw std::runtime_error("gguf: non contiguous tensor data");
            }

            const std::uint64_t padded_size =
                gguf_pad_u64(byte_size, alignment);

            entry.dim_count = dim_count;
            entry.type = static_cast<std::uint32_t>(type_raw);
            entry.byte_size = byte_size;
            entry.element_count = element_count;
            expected_offset = gguf_add_u64(expected_offset, padded_size);
            const std::size_t index = tensors.size();
            tensors.push_back(std::move(entry));
            tensor_index.emplace(tensors.back().name, index);
        }
    }

    void open(std::string_view path) {
        // The C file API wants a terminated C string; the view alone promises
        // none.
        const std::string file_path{path};
        FILE *handle = nullptr;

#ifdef _WIN32
        const std::wstring wide = gguf_utf16(file_path);

        if (wide.empty() || _wfopen_s(&handle, wide.c_str(), L"rb") != 0) {
            handle = nullptr;
        }
#else
        handle = std::fopen(file_path.c_str(), "rb");
#endif

        // The handle goes straight into the owning unique_ptr.
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
        file.reset(handle);

        if (file == nullptr) {
            throw std::runtime_error("gguf: cannot open file " + file_path);
        }

        file_size = file_length(file.get());
        reader rd{.handle = file.get(), .remaining = file_size};

        std::array<std::uint8_t, 4> header_magic{};
        rd.read_exact(header_magic.data(), sizeof(header_magic));

        if (memcmp(header_magic.data(), magic.data(), sizeof(header_magic)) !=
            0) {
            throw std::runtime_error("gguf: invalid header");
        }

        const std::uint32_t parsed_version = rd.read_u32();

        if (parsed_version == 1) {
            throw std::runtime_error("gguf: version 1 is not supported");
        }

        if (parsed_version != 2 && parsed_version != 3) {
            throw std::runtime_error("gguf: unsupported version");
        }

        version = parsed_version;
        const std::uint64_t tensor_count = rd.read_u64();
        const std::uint64_t kv_count = rd.read_u64();

        kv_read(rd, kv_count);

        alignment = default_alignment;
        const gguf_value *alignment_value = find_value(alignment_key);

        if (alignment_value != nullptr) {
            if (alignment_value->type != gguf_type::Uint32) {
                throw std::runtime_error("gguf: invalid alignment");
            }

            // The tagged scalar of the file format.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
            alignment = alignment_value->scalar.u32;
        }

        if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
            throw std::runtime_error("gguf: invalid alignment");
        }

        tensors_read(rd, tensor_count);

        log_sink::record(manotete_log_level::Info,
                         manotete_log_stage::GgufParsed, path);

        const std::uint64_t directory_end = file_size - rd.remaining;
        data_offset = gguf_pad_u64(directory_end, alignment);
    }

    [[nodiscard]] const gguf_value *find_value(std::string_view key) const {
        const auto found = kv_index.find(std::string(key));

        if (found == kv_index.end()) {
            return nullptr;
        }

        return &kvs.at(found->second).value;
    }

    void read_tensor(const gguf_tensor &tensor, void *buffer) const {
        if (tensor.byte_size == 0) {
            return;
        }

        if (buffer == nullptr) {
            throw std::invalid_argument("gguf: null tensor buffer");
        }

        const tensor_bounds bounds{
            .data_offset = data_offset,
            .file_size = file_size,
        };

        const std::uint64_t absolute_offset = tensor_data_start(bounds, tensor);

        if (gguf_fseek(file.get(), static_cast<std::int64_t>(absolute_offset),
                       SEEK_SET) != 0) {
            throw std::runtime_error("gguf: tensor seek failed");
        }

        reader rd{
            .handle = file.get(),
            .remaining = file_size - absolute_offset,
        };

        rd.read_exact(buffer, tensor.byte_size);
    }

    [[nodiscard]] std::vector<float>
    read_tensor_float(const gguf_tensor &tensor) const {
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
            .data_offset = data_offset,
            .file_size = file_size,
        };

        const std::uint64_t absolute_offset = tensor_data_start(bounds, tensor);

        if (gguf_fseek(file.get(), static_cast<std::int64_t>(absolute_offset),
                       SEEK_SET) != 0) {
            throw std::runtime_error("gguf: tensor seek failed");
        }

        reader rd{
            .handle = file.get(),
            .remaining = file_size - absolute_offset,
        };

        std::vector<float> buffer(
            static_cast<std::size_t>(tensor.element_count));

        std::vector<std::uint8_t> raw(static_cast<std::size_t>(chunk_bytes));

        std::uint64_t done = 0;
        std::uint64_t chunks = 0;

        while (done < tensor.element_count) {
            if (chunks % chunk_cancel_stride == 0) {
                cancel_registry::check();
            }

            std::uint64_t take =
                std::min(tensor.element_count - done, chunk_elements);

            rd.read_exact(raw.data(),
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
};

gguf_value gguf_state::impl::value_read(reader &rd, gguf_type type,
                                        std::uint32_t depth) {
    gguf_value value;
    value.type = type;

    if (type == gguf_type::String) {
        value.string = rd.read_string();
        return value;
    }

    if (type == gguf_type::Array) {
        value_read_array(rd, value, depth);
        return value;
    }

    rd.read_exact(&value.scalar,
                  scalar_sizes.at(static_cast<std::size_t>(type)));

    return value;
}

gguf_state::gguf_state() : impl_(std::make_unique<impl>()) {}

gguf_state::~gguf_state() = default;

void gguf_state::open(std::string_view path) { impl_->open(path); }

const gguf_value *gguf_state::find_value(std::string_view key) const {
    return impl_->find_value(key);
}

const std::vector<gguf_tensor> &gguf_state::tensors() const {
    return impl_->tensors;
}

std::optional<std::uint64_t>
gguf_state::find_tensor(std::string_view name) const {
    const auto found = impl_->tensor_index.find(std::string(name));

    if (found == impl_->tensor_index.end()) {
        return std::nullopt;
    }

    return found->second;
}

void gguf_state::read_tensor(const gguf_tensor &tensor, void *buffer) const {
    impl_->read_tensor(tensor, buffer);
}

std::vector<float>
gguf_state::read_tensor_float(const gguf_tensor &tensor) const {
    return impl_->read_tensor_float(tensor);
}
} // namespace manotete::inference::model
