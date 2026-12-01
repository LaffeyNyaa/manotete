#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "mano/inference/model/gguf.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/inference/cancel.h"
#include "mano/inference/log.h"
#include "mano/inference/ops/quant.h"

#ifdef _WIN32
#define gguf_fseek _fseeki64
#define gguf_ftell _ftelli64
#else
#define gguf_fseek fseeko
#define gguf_ftell ftello
#endif

namespace mano::inference::model {

namespace {

constexpr std::uint64_t max_string_length = 1024ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t max_array_elements = 1024ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t max_nesting = 32;
constexpr std::uint64_t max_dims = 4;
constexpr std::uint64_t ggml_type_count = 43;
constexpr std::uint64_t min_string_entry_bytes = 8;
constexpr std::uint64_t min_array_entry_bytes = 12;
constexpr const char *alignment_key = "general.alignment";
constexpr std::uint64_t default_alignment = 32;
constexpr std::uint64_t chunk_size = 1ULL << 20;
constexpr std::uint64_t tensor_cancel_stride = 64;
constexpr std::uint64_t chunk_cancel_stride = 8;

struct kv_entry {
    std::string key;
    gguf_value value;
};

struct type_entry {
    std::uint64_t block_elements;
    std::uint64_t block_bytes;
};

constexpr char magic[4] = {'G', 'G', 'U', 'F'};

constexpr std::uint64_t scalar_sizes[13] = {1, 1, 2, 2, 4, 4, 4,
                                            1, 0, 0, 8, 8, 8};

// Indexed by ggml_type, in numeric order. Empty entries {0, 0}
// mark types without a known block layout.
constexpr type_entry type_table[static_cast<std::size_t>(ggml_type_count)] = {
    {1, 4},     {1, 2},     {32, 18},   {32, 20},   {0, 0},    {0, 0},
    {32, 22},   {32, 24},   {32, 34},   {32, 36},   {256, 84}, {256, 110},
    {256, 144}, {256, 176}, {256, 210}, {256, 292}, {0, 0},    {0, 0},
    {0, 0},     {0, 0},     {0, 0},     {0, 0},     {0, 0},    {0, 0},
    {1, 1},     {1, 2},     {1, 4},     {1, 8},     {1, 8},    {0, 0},
    {1, 2},     {0, 0},     {0, 0},     {0, 0},     {256, 54}, {256, 66},
    {0, 0},     {0, 0},     {0, 0},     {32, 17},   {64, 36},  {128, 18},
    {64, 18},
};

static_assert(static_cast<std::size_t>(ggml_type::Q2_0) < ggml_type_count,
              "ggml type table does not cover every declared type");

struct reader {
    std::FILE *handle = nullptr;
    std::uint64_t remaining = 0;
};

std::uint64_t file_length(std::FILE *handle) {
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

void read_exact(reader &rd, void *dst, std::uint64_t size) {
    if (size > rd.remaining) {
        throw std::runtime_error("gguf: read past end of file");
    }

    rd.remaining -= size;

    if (size != 0 && fread(dst, 1, static_cast<std::size_t>(size), rd.handle) !=
                         static_cast<std::size_t>(size)) {
        throw std::runtime_error("gguf: unexpected end of file");
    }
}

std::uint32_t read_u32(reader &rd) {
    std::uint32_t value = 0;
    read_exact(rd, &value, sizeof(value));
    return value;
}

std::uint64_t read_u64(reader &rd) {
    std::uint64_t value = 0;
    read_exact(rd, &value, sizeof(value));
    return value;
}

std::string read_string(reader &rd) {
    const std::uint64_t length = read_u64(rd);

    if (length > max_string_length) {
        throw std::runtime_error("gguf: string length out of range");
    }

    if (length > rd.remaining) {
        throw std::runtime_error("gguf: string extends past end of file");
    }

    std::string data(static_cast<std::size_t>(length), '\0');
    read_exact(rd, data.data(), length);
    return data;
}

std::uint64_t add_u64(std::uint64_t a, std::uint64_t b) {
    if (a > std::numeric_limits<std::uint64_t>::max() - b) {
        throw std::runtime_error("gguf: size overflow");
    }

    return a + b;
}

std::uint64_t mul_u64(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        throw std::runtime_error("gguf: size overflow");
    }

    return a * b;
}

std::uint64_t pad_u64(std::uint64_t value, std::uint64_t alignment) {
    if (value > std::numeric_limits<std::uint64_t>::max() - (alignment - 1)) {
        throw std::runtime_error("gguf: size overflow");
    }

    return (value + alignment - 1) & ~(alignment - 1);
}

gguf_type read_value_type(reader &rd) {
    const std::int32_t raw = static_cast<std::int32_t>(read_u32(rd));

    if (raw < 0 || raw > static_cast<std::int32_t>(gguf_type::Float64)) {
        throw std::runtime_error("gguf: invalid value type");
    }

    return static_cast<gguf_type>(raw);
}

gguf_value value_read(reader &rd, gguf_type type, std::uint32_t depth) {
    gguf_value value;
    value.type = type;

    if (type == gguf_type::String) {
        value.string = read_string(rd);
        return value;
    }

    if (type == gguf_type::Array) {
        if (depth >= max_nesting) {
            throw std::runtime_error("gguf: array nesting too deep");
        }

        value.elem_type = read_value_type(rd);
        const std::uint64_t count = read_u64(rd);

        if (count > max_array_elements) {
            throw std::runtime_error("gguf: array length out of range");
        }

        if (count == 0) {
            return value;
        }

        if (value.elem_type == gguf_type::String) {
            if (count > rd.remaining / min_string_entry_bytes) {
                throw std::runtime_error("gguf: array length out of range");
            }

            value.strings.resize(static_cast<std::size_t>(count));

            for (std::uint64_t i = 0; i < count; ++i) {
                value.strings[static_cast<std::size_t>(i)] = read_string(rd);
            }
        } else if (value.elem_type == gguf_type::Array) {
            if (count > rd.remaining / min_array_entry_bytes) {
                throw std::runtime_error("gguf: array length out of range");
            }

            value.elements.resize(static_cast<std::size_t>(count));

            for (std::uint64_t i = 0; i < count; ++i) {
                value.elements[static_cast<std::size_t>(i)] =
                    value_read(rd, gguf_type::Array, depth + 1);
            }
        } else {
            const std::uint64_t bytes = mul_u64(
                count, scalar_sizes[static_cast<std::size_t>(value.elem_type)]);

            if (bytes > rd.remaining) {
                throw std::runtime_error("gguf: array length out of range");
            }

            value.packed.resize(static_cast<std::size_t>(bytes));
            read_exact(rd, value.packed.data(), bytes);
        }

        return value;
    }

    read_exact(rd, &value.scalar, scalar_sizes[static_cast<std::size_t>(type)]);
    return value;
}

} // namespace

struct gguf::impl {
    struct file_closer {
        void operator()(std::FILE *handle) const {
            if (handle != nullptr) {
                fclose(handle);
            }
        }
    };

    std::unique_ptr<std::FILE, file_closer> file;
    std::uint64_t file_size = 0;
    std::uint32_t version = 0;
    std::uint64_t alignment = 0;
    std::uint64_t data_offset = 0;
    std::vector<kv_entry> kvs;
    std::vector<gguf_tensor> tensors;

    const gguf_value *find_value(std::string_view key) const;
    void kv_read(reader &rd, std::uint64_t count);
    void tensors_read(reader &rd, std::uint64_t count);

    template <typename T>
    std::optional<T> read_scalar(std::string_view key, gguf_type type) const;

    template <typename T>
    std::optional<std::vector<T>> read_array(std::string_view key,
                                             gguf_type elem_type) const;

    static std::unique_ptr<impl> open_impl(const std::string &path);
};

const gguf_value *gguf::impl::find_value(std::string_view key) const {
    for (const auto &entry : kvs) {
        if (key == entry.key) {
            return &entry.value;
        }
    }

    return nullptr;
}

void gguf::impl::kv_read(reader &rd, std::uint64_t count) {
    for (std::uint64_t i = 0; i < count; ++i) {
        std::string key = read_string(rd);

        if (key.empty()) {
            throw std::runtime_error("gguf: empty metadata key");
        }

        if (find_value(key) != nullptr) {
            throw std::runtime_error("gguf: duplicate metadata key");
        }

        const gguf_type type = read_value_type(rd);
        kv_entry entry;
        entry.key = std::move(key);
        entry.value = value_read(rd, type, 0);
        kvs.push_back(std::move(entry));
    }
}

void gguf::impl::tensors_read(reader &rd, std::uint64_t count) {
    std::uint64_t expected_offset = 0;

    for (std::uint64_t i = 0; i < count; ++i) {
        if (i % tensor_cancel_stride == 0) {
            check_cancelled();
        }

        gguf_tensor entry;
        entry.name = read_string(rd);

        for (const auto &existing : tensors) {
            if (entry.name == existing.name) {
                throw std::runtime_error("gguf: duplicate tensor name");
            }
        }

        const std::uint32_t dim_count = read_u32(rd);

        if (dim_count == 0 || dim_count > max_dims) {
            throw std::runtime_error("gguf: invalid tensor dimension count");
        }

        for (std::uint32_t j = 0; j < max_dims; ++j) {
            entry.dims[j] = 1;

            if (j < dim_count) {
                entry.dims[j] = read_u64(rd);
            }
        }

        const std::int32_t type_raw = static_cast<std::int32_t>(read_u32(rd));

        if (type_raw < 0) {
            throw std::runtime_error("gguf: invalid tensor type");
        }

        const std::optional<ggml_type_info> info =
            gguf::tensor_type_info(static_cast<std::uint32_t>(type_raw));

        if (!info) {
            throw std::runtime_error("gguf: unsupported tensor type");
        }

        if (info->block_elements > 1 &&
            entry.dims[0] % info->block_elements != 0) {
            throw std::runtime_error("gguf: tensor shape misaligned");
        }

        std::uint64_t element_count = 1;

        for (std::uint32_t j = 0; j < max_dims; ++j) {
            element_count = mul_u64(element_count, entry.dims[j]);
        }

        const std::uint64_t byte_size =
            mul_u64(element_count / info->block_elements, info->block_bytes);

        entry.offset = read_u64(rd);

        if (entry.offset != expected_offset) {
            throw std::runtime_error("gguf: non contiguous tensor data");
        }

        const std::uint64_t padded_size = pad_u64(byte_size, alignment);
        entry.dim_count = dim_count;
        entry.type = static_cast<std::uint32_t>(type_raw);
        entry.byte_size = byte_size;
        entry.element_count = element_count;
        expected_offset = add_u64(expected_offset, padded_size);
        tensors.push_back(std::move(entry));
    }
}

template <typename T>
std::optional<T> gguf::impl::read_scalar(std::string_view key,
                                         gguf_type type) const {
    const gguf_value *value = find_value(key);

    if (value == nullptr || value->type != type) {
        return std::nullopt;
    }

    T out{};
    memcpy(&out, &value->scalar, sizeof(out));
    return out;
}

template <typename T>
std::optional<std::vector<T>>
gguf::impl::read_array(std::string_view key, gguf_type elem_type) const {
    const gguf_value *value = find_value(key);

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

std::unique_ptr<gguf::impl> gguf::impl::open_impl(const std::string &path) {
    auto ctx = std::make_unique<gguf::impl>();
    ctx->file.reset(fopen(path.c_str(), "rb"));

    if (ctx->file == nullptr) {
        throw std::runtime_error("gguf: cannot open file " + path);
    }

    ctx->file_size = file_length(ctx->file.get());
    reader rd{ctx->file.get(), ctx->file_size};

    std::uint8_t header_magic[4];
    read_exact(rd, header_magic, sizeof(header_magic));

    if (memcmp(header_magic, magic, sizeof(header_magic)) != 0) {
        throw std::runtime_error("gguf: invalid header");
    }

    const std::uint32_t version = read_u32(rd);

    if (version == 1) {
        throw std::runtime_error("gguf: version 1 is not supported");
    }

    if (version != 2 && version != 3) {
        throw std::runtime_error("gguf: unsupported version");
    }

    ctx->version = version;

    const std::uint64_t tensor_count = read_u64(rd);
    const std::uint64_t kv_count = read_u64(rd);

    ctx->kv_read(rd, kv_count);

    ctx->alignment = default_alignment;
    const gguf_value *alignment_value = ctx->find_value(alignment_key);

    if (alignment_value != nullptr) {
        if (alignment_value->type != gguf_type::Uint32) {
            throw std::runtime_error("gguf: invalid alignment");
        }

        ctx->alignment = alignment_value->scalar.u32;
    }

    if (ctx->alignment == 0 || (ctx->alignment & (ctx->alignment - 1)) != 0) {
        throw std::runtime_error("gguf: invalid alignment");
    }

    ctx->tensors_read(rd, tensor_count);
    log_record(mano_log_level::Info, mano_log_stage::GgufParsed, path);

    const std::uint64_t directory_end = ctx->file_size - rd.remaining;
    ctx->data_offset = pad_u64(directory_end, ctx->alignment);
    return ctx;
}

gguf::gguf(const std::string &path) : impl_(impl::open_impl(path)) {}

gguf::~gguf() = default;

std::optional<std::uint32_t> gguf::get_u32(std::string_view key) const {
    return impl_->read_scalar<std::uint32_t>(key, gguf_type::Uint32);
}

std::optional<std::uint64_t> gguf::get_u64(std::string_view key) const {
    return impl_->read_scalar<std::uint64_t>(key, gguf_type::Uint64);
}

std::optional<std::int32_t> gguf::get_i32(std::string_view key) const {
    return impl_->read_scalar<std::int32_t>(key, gguf_type::Int32);
}

std::optional<std::int64_t> gguf::get_i64(std::string_view key) const {
    return impl_->read_scalar<std::int64_t>(key, gguf_type::Int64);
}

std::optional<float> gguf::get_f32(std::string_view key) const {
    return impl_->read_scalar<float>(key, gguf_type::Float32);
}

std::optional<double> gguf::get_f64(std::string_view key) const {
    return impl_->read_scalar<double>(key, gguf_type::Float64);
}

std::optional<bool> gguf::get_bool(std::string_view key) const {
    const gguf_value *value = impl_->find_value(key);

    if (value == nullptr || value->type != gguf_type::Bool) {
        return std::nullopt;
    }

    return value->scalar.boolean != 0;
}

std::optional<std::string_view> gguf::get_string(std::string_view key) const {
    const gguf_value *value = impl_->find_value(key);

    if (value == nullptr || value->type != gguf_type::String) {
        return std::nullopt;
    }

    return std::string_view(value->string);
}

std::optional<std::vector<std::string_view>>
gguf::get_string_array(std::string_view key) const {
    const gguf_value *value = impl_->find_value(key);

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
    return impl_->read_array<std::int32_t>(key, gguf_type::Int32);
}

std::optional<std::vector<float>>
gguf::get_f32_array(std::string_view key) const {
    return impl_->read_array<float>(key, gguf_type::Float32);
}

const gguf_tensor &gguf::tensor(std::uint64_t index) const {
    if (index >= impl_->tensors.size()) {
        throw std::out_of_range("gguf: tensor index out of range");
    }

    return impl_->tensors[static_cast<std::size_t>(index)];
}

std::optional<std::uint64_t> gguf::find_tensor(std::string_view name) const {
    for (std::size_t i = 0; i < impl_->tensors.size(); ++i) {
        if (name == impl_->tensors[i].name) {
            return i;
        }
    }

    return std::nullopt;
}

namespace {

std::uint64_t tensor_data_start(std::uint64_t data_offset,
                                std::uint64_t file_size,
                                const gguf_tensor &tensor) {
    const std::uint64_t absolute_offset = add_u64(data_offset, tensor.offset);

    if (absolute_offset > file_size ||
        tensor.byte_size > file_size - absolute_offset ||
        absolute_offset > static_cast<std::uint64_t>(INT64_MAX)) {
        throw std::runtime_error("gguf: tensor data out of range");
    }

    return absolute_offset;
}

} // namespace

void gguf::read_tensor(const gguf_tensor &tensor, void *buffer) const {
    if (tensor.byte_size == 0) {
        return;
    }

    if (buffer == nullptr) {
        throw std::invalid_argument("gguf: null tensor buffer");
    }

    const std::uint64_t absolute_offset =
        tensor_data_start(impl_->data_offset, impl_->file_size, tensor);

    if (gguf_fseek(impl_->file.get(),
                   static_cast<std::int64_t>(absolute_offset), SEEK_SET) != 0) {
        throw std::runtime_error("gguf: tensor seek failed");
    }

    reader rd{impl_->file.get(), impl_->file_size - absolute_offset};
    read_exact(rd, buffer, tensor.byte_size);
}

std::vector<float> gguf::read_tensor_float(const gguf_tensor &tensor) const {
    const std::optional<ggml_type_info> info = tensor_type_info(tensor.type);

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
        chunk_size - chunk_size % info->block_elements;

    if (chunk_elements == 0) {
        throw std::runtime_error("gguf: tensor block larger than chunk");
    }

    const std::uint64_t chunk_bytes =
        chunk_elements / info->block_elements * info->block_bytes;

    const std::uint64_t absolute_offset =
        tensor_data_start(impl_->data_offset, impl_->file_size, tensor);

    if (gguf_fseek(impl_->file.get(),
                   static_cast<std::int64_t>(absolute_offset), SEEK_SET) != 0) {
        throw std::runtime_error("gguf: tensor seek failed");
    }

    reader rd{impl_->file.get(), impl_->file_size - absolute_offset};

    std::vector<float> buffer(static_cast<std::size_t>(tensor.element_count));
    std::vector<std::uint8_t> raw(static_cast<std::size_t>(chunk_bytes));

    std::uint64_t done = 0;
    std::uint64_t chunks = 0;

    while (done < tensor.element_count) {
        if (chunks % chunk_cancel_stride == 0) {
            check_cancelled();
        }

        std::uint64_t take = tensor.element_count - done;

        if (take > chunk_elements) {
            take = chunk_elements;
        }

        read_exact(rd, raw.data(),
                   take / info->block_elements * info->block_bytes);

        float *dst = buffer.data() + done;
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

    const type_entry &entry = type_table[type];

    if (entry.block_elements == 0) {
        return std::nullopt;
    }

    return ggml_type_info{entry.block_elements, entry.block_bytes};
}

} // namespace mano::inference::model
