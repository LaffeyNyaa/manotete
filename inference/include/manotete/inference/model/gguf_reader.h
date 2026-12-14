#ifndef MANOTETE_INFERENCE_MODEL_GGUF_READER_H
#define MANOTETE_INFERENCE_MODEL_GGUF_READER_H

#include <cstdint>
#include <cstdio>
#include <string>

#ifdef _WIN32
#define gguf_fseek _fseeki64
#define gguf_ftell _ftelli64
#else
#define gguf_fseek fseeko
#define gguf_ftell ftello
#endif

namespace manotete::inference::model {
/** Bounded view over the open container; every read shrinks `remaining`. */
struct reader {
    std::FILE *handle = nullptr;
    std::uint64_t remaining = 0;
};

void gguf_read_exact(reader &rd, void *dst, std::uint64_t size);

std::uint32_t gguf_read_u32(reader &rd);

std::uint64_t gguf_read_u64(reader &rd);

std::string gguf_read_string(reader &rd);

std::uint64_t gguf_add_u64(std::uint64_t a, std::uint64_t b);

std::uint64_t gguf_mul_u64(std::uint64_t a, std::uint64_t b);

std::uint64_t gguf_pad_u64(std::uint64_t value, std::uint64_t alignment);
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_READER_H
