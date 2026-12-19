#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

#include "manotete/inference/log.h"
#include "manotete/inference/model/gguf_state.h"

namespace manotete::inference::model {
namespace {
/// The gguf key that carries the tensor alignment; the view carries the
/// length with the key, so the lookup never measures it.
constexpr std::string_view alignment_key = "general.alignment";

constexpr std::uint64_t default_alignment = 32;
constexpr std::array<char, 4> magic = {'G', 'G', 'U', 'F'};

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

void gguf_open(gguf_state &state, std::string_view path) {
    // fopen wants a terminated C string; the view alone promises none.
    const std::string file_path{path};

    // The handle goes straight into the owning unique_ptr.
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    state.file.reset(fopen(file_path.c_str(), "rb"));

    if (state.file == nullptr) {
        throw std::runtime_error("gguf: cannot open file " + file_path);
    }

    state.file_size = file_length(state.file.get());
    reader rd{.handle = state.file.get(), .remaining = state.file_size};

    std::array<std::uint8_t, 4> header_magic{};
    gguf_read_exact(rd, header_magic.data(), sizeof(header_magic));

    if (memcmp(header_magic.data(), magic.data(), sizeof(header_magic)) != 0) {
        throw std::runtime_error("gguf: invalid header");
    }

    const std::uint32_t version = gguf_read_u32(rd);

    if (version == 1) {
        throw std::runtime_error("gguf: version 1 is not supported");
    }

    if (version != 2 && version != 3) {
        throw std::runtime_error("gguf: unsupported version");
    }

    state.version = version;

    const std::uint64_t tensor_count = gguf_read_u64(rd);
    const std::uint64_t kv_count = gguf_read_u64(rd);

    gguf_kv_read(state, rd, kv_count);

    state.alignment = default_alignment;
    const gguf_value *alignment_value = gguf_find_value(state, alignment_key);

    if (alignment_value != nullptr) {
        if (alignment_value->type != gguf_type::Uint32) {
            throw std::runtime_error("gguf: invalid alignment");
        }

        // The tagged scalar of the file format.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
        state.alignment = alignment_value->scalar.u32;
    }

    if (state.alignment == 0 ||
        (state.alignment & (state.alignment - 1)) != 0) {
        throw std::runtime_error("gguf: invalid alignment");
    }

    gguf_tensors_read(state, rd, tensor_count);
    log_record(manotete_log_level::Info, manotete_log_stage::GgufParsed, path);

    const std::uint64_t directory_end = state.file_size - rd.remaining;
    state.data_offset = gguf_pad_u64(directory_end, state.alignment);
}
} // namespace manotete::inference::model
