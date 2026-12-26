#ifndef MANOTETE_INFERENCE_MODEL_GGUF_TYPES_H
#define MANOTETE_INFERENCE_MODEL_GGUF_TYPES_H

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace manotete::inference::model {
enum class gguf_type : std::uint8_t {
    Uint8 = 0,
    Int8 = 1,
    Uint16 = 2,
    Int16 = 3,
    Uint32 = 4,
    Int32 = 5,
    Float32 = 6,
    Bool = 7,
    String = 8,
    Array = 9,
    Uint64 = 10,
    Int64 = 11,
    Float64 = 12,
};

// Enumerator names mirror upstream ggml type ids; PascalCase is intentionally
// waived here.
/// Tensor storage types, using the GGML type ids found in GGUF files.
enum class ggml_type : std::uint8_t {
    F32 = 0,
    F16 = 1,
    Q4_0 = 2,
    Q4_1 = 3,
    Q5_0 = 6,
    Q5_1 = 7,
    Q8_0 = 8,
    Q8_1 = 9,
    Q2_K = 10,
    Q3_K = 11,
    Q4_K = 12,
    Q5_K = 13,
    Q6_K = 14,
    Q8_K = 15,
    I8 = 24,
    I16 = 25,
    I32 = 26,
    I64 = 27,
    F64 = 28,
    BF16 = 30,
    TQ1_0 = 34,
    TQ2_0 = 35,
    MXFP4 = 39,
    NVFP4 = 40,
    Q1_0 = 41,
    Q2_0 = 42,
};

/// A GGUF metadata value. Multi-byte array elements keep the little-endian byte
/// order of the file.
// The tagged scalar storage of the file format. gguf_type names the active
// member.
// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)
struct gguf_value {
    gguf_type type = gguf_type::Uint8;

    union {
        std::uint8_t u8;
        std::int8_t i8;
        std::uint16_t u16;
        std::int16_t i16;
        std::uint32_t u32;
        std::int32_t i32;
        float f32;
        std::uint8_t boolean;
        std::uint64_t u64;
        std::int64_t i64;
        double f64;
    } scalar = {};

    // NOLINTEND(cppcoreguidelines-pro-type-union-access)
    gguf_type elem_type = gguf_type::Uint8;
    std::string string;
    std::vector<std::string> strings;
    std::vector<gguf_value> elements;
    std::vector<std::uint8_t> packed;
};

struct gguf_tensor {
    std::string name;
    std::uint32_t dim_count = 0;
    std::array<std::uint64_t, 4> dims{};
    std::uint32_t type = 0;
    std::uint64_t offset = 0;
    std::uint64_t byte_size = 0;
    std::uint64_t element_count = 0;
};

struct ggml_type_info {
    std::uint64_t block_elements;
    std::uint64_t block_bytes;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_TYPES_H
