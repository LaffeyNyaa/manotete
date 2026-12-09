#include "manotete/inference/model/gguf_reader.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace manotete::inference::model {
namespace {

constexpr std::uint64_t max_string_length = 1024ULL * 1024ULL * 1024ULL;

} // namespace

void gguf_read_exact(reader &rd, void *dst, std::uint64_t size) {
    if (size > rd.remaining) {
        throw std::runtime_error("gguf: read past end of file");
    }

    rd.remaining -= size;

    if (size != 0 && fread(dst, 1, static_cast<std::size_t>(size), rd.handle) !=
                         static_cast<std::size_t>(size)) {
        throw std::runtime_error("gguf: unexpected end of file");
    }
}

std::uint32_t gguf_read_u32(reader &rd) {
    std::uint32_t value = 0;
    gguf_read_exact(rd, &value, sizeof(value));
    return value;
}

std::uint64_t gguf_read_u64(reader &rd) {
    std::uint64_t value = 0;
    gguf_read_exact(rd, &value, sizeof(value));
    return value;
}

std::string gguf_read_string(reader &rd) {
    const std::uint64_t length = gguf_read_u64(rd);

    if (length > max_string_length) {
        throw std::runtime_error("gguf: string length out of range");
    }

    if (length > rd.remaining) {
        throw std::runtime_error("gguf: string extends past end of file");
    }

    std::string data(static_cast<std::size_t>(length), '\0');
    gguf_read_exact(rd, data.data(), length);
    return data;
}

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

} // namespace manotete::inference::model
