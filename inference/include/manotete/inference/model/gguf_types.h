#ifndef MANO_INFERENCE_MODEL_GGUF_TYPES_H
#define MANO_INFERENCE_MODEL_GGUF_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// The value of one GGUF metadata entry. The file format tags every value with
/// a type: a number lands in `scalar`/`real`, a string in `text`, and an array
/// keeps its elements in one of two shapes — a chain of values when they are
/// strings, the raw little-endian bytes in `packed` when they are numbers,
/// because dequantization wants the bytes, not a per-element node.
typedef struct mano_gguf_value mano_gguf_value_t;

/// A metadata value's type tag, in the order the file format numbers them.
typedef enum mano_gguf_type {
    MANO_GGUF_TYPE_UINT8 = 0,
    MANO_GGUF_TYPE_INT8,
    MANO_GGUF_TYPE_UINT16,
    MANO_GGUF_TYPE_INT16,
    MANO_GGUF_TYPE_UINT32,
    MANO_GGUF_TYPE_INT32,
    MANO_GGUF_TYPE_FLOAT32,
    MANO_GGUF_TYPE_BOOL,
    MANO_GGUF_TYPE_STRING,
    MANO_GGUF_TYPE_ARRAY,
    MANO_GGUF_TYPE_UINT64,
    MANO_GGUF_TYPE_INT64,
    MANO_GGUF_TYPE_FLOAT64
} mano_gguf_type_t;

/// The tensor storage types, using the GGML type ids found in GGUF files.
typedef enum mano_ggml_type {
    MANO_GGML_TYPE_F32 = 0,
    MANO_GGML_TYPE_F16 = 1,
    MANO_GGML_TYPE_Q4_0 = 2,
    MANO_GGML_TYPE_Q4_1 = 3,
    MANO_GGML_TYPE_Q5_0 = 6,
    MANO_GGML_TYPE_Q5_1 = 7,
    MANO_GGML_TYPE_Q8_0 = 8,
    MANO_GGML_TYPE_Q8_1 = 9,
    MANO_GGML_TYPE_Q2_K = 10,
    MANO_GGML_TYPE_Q3_K = 11,
    MANO_GGML_TYPE_Q4_K = 12,
    MANO_GGML_TYPE_Q5_K = 13,
    MANO_GGML_TYPE_Q6_K = 14,
    MANO_GGML_TYPE_Q8_K = 15,
    MANO_GGML_TYPE_I8 = 24,
    MANO_GGML_TYPE_I16 = 25,
    MANO_GGML_TYPE_I32 = 26,
    MANO_GGML_TYPE_I64 = 27,
    MANO_GGML_TYPE_F64 = 28,
    MANO_GGML_TYPE_BF16 = 30,
    MANO_GGML_TYPE_TQ1_0 = 34,
    MANO_GGML_TYPE_TQ2_0 = 35,
    MANO_GGML_TYPE_MXFP4 = 39,
    MANO_GGML_TYPE_NVFP4 = 40,
    MANO_GGML_TYPE_Q1_0 = 41,
    MANO_GGML_TYPE_Q2_0 = 42
} mano_ggml_type_t;

/// One tensor of the file's directory: the payload stays in the file until it
/// is read, and `offset` is relative to the first payload byte.
typedef struct mano_gguf_tensor {
    char *name;
    size_t name_size;
    uint32_t dim_count;
    uint64_t dims[4];
    uint32_t type;
    uint64_t offset;
    uint64_t byte_size;
    uint64_t element_count;
} mano_gguf_tensor_t;

/// How one tensor storage type packs its elements into blocks.
typedef struct mano_ggml_type_info {
    uint64_t block_elements;
    uint64_t block_bytes;
} mano_ggml_type_info_t;

/// One metadata value. `elements` chains the elements of a string array in file
/// order and is NULL for every other kind; `packed` holds the raw bytes of a
/// numeric array, also in file order.
typedef struct mano_gguf_value {
    mano_gguf_type_t type;
    mano_gguf_type_t element_type;
    int64_t scalar;
    double real;
    char *text;
    size_t text_size;
    mano_gguf_value_t *elements;
    unsigned char *packed;
    size_t packed_size;
} mano_gguf_value_t;

#endif // MANO_INFERENCE_MODEL_GGUF_TYPES_H
