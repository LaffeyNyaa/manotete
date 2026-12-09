#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

#include "manotete/inference/log.h"
#include "manotete/inference/model/gguf_state.h"

namespace manotete::inference::model {
namespace {

constexpr const char *alignment_key = "general.alignment";
constexpr std::uint64_t default_alignment = 32;
constexpr char magic[4] = {'G', 'G', 'U', 'F'};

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

} // namespace

gguf_state gguf_open(const std::string &path) {
    gguf_state ctx;
    ctx.file.reset(fopen(path.c_str(), "rb"));

    if (ctx.file == nullptr) {
        throw std::runtime_error("gguf: cannot open file " + path);
    }

    ctx.file_size = file_length(ctx.file.get());
    reader rd{ctx.file.get(), ctx.file_size};

    std::uint8_t header_magic[4];
    gguf_read_exact(rd, header_magic, sizeof(header_magic));

    if (memcmp(header_magic, magic, sizeof(header_magic)) != 0) {
        throw std::runtime_error("gguf: invalid header");
    }

    const std::uint32_t version = gguf_read_u32(rd);

    if (version == 1) {
        throw std::runtime_error("gguf: version 1 is not supported");
    }

    if (version != 2 && version != 3) {
        throw std::runtime_error("gguf: unsupported version");
    }

    ctx.version = version;

    const std::uint64_t tensor_count = gguf_read_u64(rd);
    const std::uint64_t kv_count = gguf_read_u64(rd);

    gguf_kv_read(ctx, rd, kv_count);

    ctx.alignment = default_alignment;
    const gguf_value *alignment_value = gguf_find_value(ctx, alignment_key);

    if (alignment_value != nullptr) {
        if (alignment_value->type != gguf_type::Uint32) {
            throw std::runtime_error("gguf: invalid alignment");
        }

        ctx.alignment = alignment_value->scalar.u32;
    }

    if (ctx.alignment == 0 || (ctx.alignment & (ctx.alignment - 1)) != 0) {
        throw std::runtime_error("gguf: invalid alignment");
    }

    gguf_tensors_read(ctx, rd, tensor_count);
    log_record(manotete_log_level::Info, manotete_log_stage::GgufParsed, path);

    const std::uint64_t directory_end = ctx.file_size - rd.remaining;
    ctx.data_offset = gguf_pad_u64(directory_end, ctx.alignment);
    return ctx;
}

} // namespace manotete::inference::model
