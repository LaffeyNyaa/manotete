#include "manotete/inference/model/gguf_state.h"

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/model/gguf.h"
#include "manotete/inference/ops/dequantizer.h"

static const uint64_t MAX_STRING_LENGTH = 1024ULL * 1024ULL * 1024ULL;
static const uint64_t MAX_ARRAY_ELEMENTS = 1024ULL * 1024ULL * 1024ULL;
static const uint32_t MAX_NESTING = 32U;
static const uint64_t MIN_STRING_ENTRY_BYTES = 8U;
static const uint64_t MIN_ARRAY_ENTRY_BYTES = 12U;
static const uint64_t CHUNK_SIZE = 1ULL << 20ULL;
static const uint64_t CHUNK_CANCEL_STRIDE = 8U;

// Indexed by metadata value type: byte width of one scalar value of that type.
static const uint64_t SCALAR_SIZES[13] = {
    1U, 1U, 2U, 2U, 4U, 4U, 4U, 1U, 0U, 0U, 8U, 8U, 8U,
};

// Indexed by GGML storage type id, in numeric order. A zero block size marks
// a type without a known block layout, which this build cannot decode.
typedef struct gguf_type_entry {
    uint64_t block_elements;
    uint64_t block_bytes;
} gguf_type_entry;

static const size_t GGML_TYPE_COUNT = 43U;

static const gguf_type_entry TYPE_TABLE[43] = {
    {1U, 4U},     {1U, 2U},     {32U, 18U},   {32U, 20U},   {0U, 0U},
    {0U, 0U},     {32U, 22U},   {32U, 24U},   {32U, 34U},   {32U, 36U},
    {256U, 84U},  {256U, 110U}, {256U, 144U}, {256U, 176U}, {256U, 210U},
    {256U, 292U}, {0U, 0U},     {0U, 0U},     {0U, 0U},     {0U, 0U},
    {0U, 0U},     {0U, 0U},     {0U, 0U},     {0U, 0U},     {1U, 1U},
    {1U, 2U},     {1U, 4U},     {1U, 8U},     {1U, 8U},     {0U, 0U},
    {1U, 2U},     {0U, 0U},     {0U, 0U},     {0U, 0U},     {256U, 54U},
    {256U, 66U},  {0U, 0U},     {0U, 0U},     {0U, 0U},     {32U, 17U},
    {64U, 36U},   {128U, 18U},  {64U, 18U},
};

static bool type_lookup(uint32_t type, gguf_type_entry *out) {
    if ((size_t)type >= GGML_TYPE_COUNT) {
        return false;
    }

    const gguf_type_entry entry = TYPE_TABLE[type];

    if (entry.block_elements == 0U) {
        return false;
    }

    *out = entry;
    return true;
}

static bool checked_mul_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (a != 0U && b > UINT64_MAX / a) {
        return false;
    }

    *out = a * b;
    return true;
}

void mano_gguf_reader_init(mano_gguf_reader_t *reader, FILE *file,
                           uint64_t file_size) {
    reader->file = file;
    reader->remaining = file_size;
    reader->status = MANO_OK;
}

void mano_gguf_reader_bytes(mano_gguf_reader_t *reader, void *dst,
                            uint64_t size) {
    if (reader->status != MANO_OK) {
        return;
    }

    if (size > reader->remaining) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    reader->remaining -= size;

    if (size != 0U &&
        fread(dst, 1U, (size_t)size, reader->file) != (size_t)size) {
        reader->status = MANO_ERR_PARSE;
    }
}

uint32_t mano_gguf_reader_u32(mano_gguf_reader_t *reader) {
    uint32_t value = 0U;
    mano_gguf_reader_bytes(reader, &value, sizeof value);
    return value;
}

uint64_t mano_gguf_reader_u64(mano_gguf_reader_t *reader) {
    uint64_t value = 0U;
    mano_gguf_reader_bytes(reader, &value, sizeof value);
    return value;
}

void mano_gguf_reader_text(mano_gguf_reader_t *reader, char **text,
                           size_t *size) {
    if (reader->status != MANO_OK) {
        return;
    }

    const uint64_t length = mano_gguf_reader_u64(reader);

    if (reader->status != MANO_OK) {
        return;
    }

    if (length > MAX_STRING_LENGTH || length > reader->remaining) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    char *buffer = malloc((size_t)length + 1U);

    if (buffer == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return;
    }

    mano_gguf_reader_bytes(reader, buffer, length);

    if (reader->status != MANO_OK) {
        free(buffer);
        return;
    }

    buffer[(size_t)length] = '\0';
    *text = buffer;
    *size = (size_t)length;
}

bool mano_gguf_reader_type(mano_gguf_reader_t *reader, mano_gguf_type_t *out) {
    const uint32_t raw = mano_gguf_reader_u32(reader);

    if (reader->status != MANO_OK) {
        return false;
    }

    if (raw > (uint32_t)MANO_GGUF_TYPE_FLOAT64) {
        reader->status = MANO_ERR_PARSE;
        return false;
    }

    *out = (mano_gguf_type_t)raw;
    return true;
}

void mano_gguf_reader_value_clear(mano_gguf_value_t *value) {
    if (value == NULL) {
        return;
    }

    free(value->text);
    free(value->packed);

    if (value->elements != NULL) {
        for (mano_gguf_value_t *node = value->elements; node != NULL;
             node = node->elements) {
            free(node->text);
        }

        free(value->elements);
    }

    memset(value, 0, sizeof *value);
}

// Decodes a scalar into the value's tagged storage. Integer values keep their
// mathematical value in `scalar`; floats keep theirs in `real`.
static void value_read_scalar(mano_gguf_reader_t *reader,
                              mano_gguf_value_t *value) {
    unsigned char bytes[8] = {0};

    mano_gguf_reader_bytes(reader, bytes, SCALAR_SIZES[(size_t)value->type]);

    if (reader->status != MANO_OK) {
        return;
    }

    switch (value->type) {
    case MANO_GGUF_TYPE_UINT8:
    case MANO_GGUF_TYPE_BOOL:
        value->scalar = (int64_t)bytes[0];
        break;

    case MANO_GGUF_TYPE_INT8: {
        int8_t number = 0;

        memcpy(&number, bytes, sizeof number);
        value->scalar = (int64_t)number;
        break;
    }

    case MANO_GGUF_TYPE_UINT16: {
        uint16_t number = 0U;

        memcpy(&number, bytes, sizeof number);
        value->scalar = (int64_t)number;
        break;
    }

    case MANO_GGUF_TYPE_INT16: {
        int16_t number = 0;

        memcpy(&number, bytes, sizeof number);
        value->scalar = (int64_t)number;
        break;
    }

    case MANO_GGUF_TYPE_UINT32: {
        uint32_t number = 0U;

        memcpy(&number, bytes, sizeof number);
        value->scalar = (int64_t)number;
        break;
    }

    case MANO_GGUF_TYPE_INT32: {
        int32_t number = 0;

        memcpy(&number, bytes, sizeof number);
        value->scalar = (int64_t)number;
        break;
    }

    case MANO_GGUF_TYPE_FLOAT32: {
        float number = 0.0F;

        memcpy(&number, bytes, sizeof number);
        value->real = (double)number;
        break;
    }

    case MANO_GGUF_TYPE_UINT64:
    case MANO_GGUF_TYPE_INT64:
        memcpy(&value->scalar, bytes, sizeof value->scalar);
        break;

    case MANO_GGUF_TYPE_FLOAT64: {
        double number = 0.0;

        memcpy(&number, bytes, sizeof number);
        value->real = number;
        break;
    }

    default:
        break;
    }
}

static void value_read(mano_gguf_reader_t *reader, mano_gguf_type_t type,
                       uint32_t depth, mano_gguf_value_t *value);

static void value_read_strings(mano_gguf_reader_t *reader,
                               mano_gguf_value_t *value, uint64_t count) {
    if (count > reader->remaining / MIN_STRING_ENTRY_BYTES) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    if (count > (uint64_t)(SIZE_MAX / sizeof(mano_gguf_value_t))) {
        reader->status = MANO_ERR_ALLOC;
        return;
    }

    mano_gguf_value_t *nodes = calloc((size_t)count, sizeof *nodes);

    if (nodes == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return;
    }

    // The nodes live in one block, so the chain ends at a NULL pointer and the
    // block frees in one call once every text inside it is released.
    value->elements = nodes;

    for (uint64_t i = 0U; i < count; ++i) {
        nodes[i].type = MANO_GGUF_TYPE_STRING;

        if (i + 1U < count) {
            nodes[i].elements = &nodes[i + 1U];
        }

        mano_gguf_reader_text(reader, &nodes[i].text, &nodes[i].text_size);

        if (reader->status != MANO_OK) {
            return;
        }
    }
}

static void value_read_packed(mano_gguf_reader_t *reader,
                              mano_gguf_value_t *value, uint64_t count) {
    uint64_t size = 0U;

    if (!checked_mul_u64(count, SCALAR_SIZES[(size_t)value->element_type],
                         &size) ||
        size > reader->remaining) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    unsigned char *packed = malloc((size_t)size);

    if (packed == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return;
    }

    value->packed = packed;
    value->packed_size = (size_t)size;
    mano_gguf_reader_bytes(reader, packed, size);
}

// An array of arrays has no exposed shape in the borrowed value view, so its
// elements are parsed and released without being kept.
static void value_read_elements(mano_gguf_reader_t *reader, uint32_t depth,
                                uint64_t count) {
    if (count > reader->remaining / MIN_ARRAY_ENTRY_BYTES) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    for (uint64_t i = 0U; i < count; ++i) {
        mano_gguf_value_t element;

        memset(&element, 0, sizeof element);
        value_read(reader, MANO_GGUF_TYPE_ARRAY, depth + 1U, &element);
        mano_gguf_reader_value_clear(&element);

        if (reader->status != MANO_OK) {
            return;
        }
    }
}

static void value_read_array(mano_gguf_reader_t *reader, uint32_t depth,
                             mano_gguf_value_t *value) {
    if (depth >= MAX_NESTING) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    value->type = MANO_GGUF_TYPE_ARRAY;

    if (!mano_gguf_reader_type(reader, &value->element_type)) {
        return;
    }

    const uint64_t count = mano_gguf_reader_u64(reader);

    if (reader->status != MANO_OK) {
        return;
    }

    if (count > MAX_ARRAY_ELEMENTS) {
        reader->status = MANO_ERR_PARSE;
        return;
    }

    if (count == 0U) {
        return;
    }

    if (value->element_type == MANO_GGUF_TYPE_STRING) {
        value_read_strings(reader, value, count);
    } else if (value->element_type == MANO_GGUF_TYPE_ARRAY) {
        value_read_elements(reader, depth, count);
    } else {
        value_read_packed(reader, value, count);
    }
}

static void value_read(mano_gguf_reader_t *reader, mano_gguf_type_t type,
                       uint32_t depth, mano_gguf_value_t *value) {
    memset(value, 0, sizeof *value);
    value->type = type;

    if (type == MANO_GGUF_TYPE_STRING) {
        mano_gguf_reader_text(reader, &value->text, &value->text_size);
        return;
    }

    if (type == MANO_GGUF_TYPE_ARRAY) {
        value_read_array(reader, depth, value);
        return;
    }

    value_read_scalar(reader, value);
}

void mano_gguf_reader_value(mano_gguf_reader_t *reader, mano_gguf_type_t type,
                            uint32_t depth, mano_gguf_value_t *value) {
    value_read(reader, type, depth, value);
}

mano_status_t mano_gguf_type_info(uint32_t type, mano_ggml_type_info_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    gguf_type_entry entry;

    if (!type_lookup(type, &entry)) {
        return MANO_ERR_UNSUPPORTED;
    }

    *out = (mano_ggml_type_info_t){
        .block_elements = entry.block_elements,
        .block_bytes = entry.block_bytes,
    };

    return MANO_OK;
}

mano_status_t mano_gguf_state_weight_type(uint32_t type,
                                          mano_weight_type_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    switch (type) {
    case MANO_GGML_TYPE_F32:
        *out = MANO_WEIGHT_TYPE_F32;
        return MANO_OK;

    case MANO_GGML_TYPE_F16:
        *out = MANO_WEIGHT_TYPE_F16;
        return MANO_OK;

    case MANO_GGML_TYPE_Q4_K:
        *out = MANO_WEIGHT_TYPE_Q4_K;
        return MANO_OK;

    case MANO_GGML_TYPE_Q6_K:
        *out = MANO_WEIGHT_TYPE_Q6_K;
        return MANO_OK;

    default:
        return MANO_ERR_UNSUPPORTED;
    }
}

// Resolves the payload offset of a tensor and checks that the whole payload
// lies inside the file and at an offset the C library can seek to.
static mano_status_t tensor_data_start(uint64_t file_size, uint64_t data_offset,
                                       const mano_gguf_tensor_t *tensor,
                                       uint64_t *out_offset) {
    if (data_offset > UINT64_MAX - tensor->offset) {
        return MANO_ERR_PARSE;
    }

    const uint64_t absolute = data_offset + tensor->offset;

    if (absolute > file_size || tensor->byte_size > file_size - absolute) {
        return MANO_ERR_PARSE;
    }

    if (absolute > (uint64_t)LONG_MAX) {
        return MANO_ERR_PARSE;
    }

    *out_offset = absolute;
    return MANO_OK;
}

mano_status_t mano_gguf_state_read_tensor(FILE *file, uint64_t file_size,
                                          uint64_t data_offset,
                                          const mano_gguf_tensor_t *tensor,
                                          void *buffer, size_t buffer_size) {
    if (file == NULL || tensor == NULL) {
        return MANO_ERR_INVALID;
    }

    if (tensor->byte_size == 0U) {
        return MANO_OK;
    }

    if (buffer == NULL) {
        return MANO_ERR_INVALID;
    }

    if ((uint64_t)buffer_size != tensor->byte_size) {
        return MANO_ERR_RANGE;
    }

    uint64_t absolute = 0U;

    const mano_status_t status =
        tensor_data_start(file_size, data_offset, tensor, &absolute);

    if (status != MANO_OK) {
        return status;
    }

    if (fseek(file, (long)absolute, SEEK_SET) != 0) {
        return MANO_ERR_IO;
    }

    if (fread(buffer, 1U, (size_t)tensor->byte_size, file) !=
        (size_t)tensor->byte_size) {
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

mano_status_t mano_gguf_state_read_tensor_float(
    FILE *file, uint64_t file_size, uint64_t data_offset,
    const mano_gguf_tensor_t *tensor, float **out, size_t *out_count) {
    if (file == NULL || tensor == NULL || out == NULL || out_count == NULL) {
        return MANO_ERR_INVALID;
    }

    gguf_type_entry entry;

    if (!type_lookup(tensor->type, &entry)) {
        return MANO_ERR_UNSUPPORTED;
    }

    mano_weight_type_t weight_type = MANO_WEIGHT_TYPE_F32;

    if (mano_gguf_state_weight_type(tensor->type, &weight_type) != MANO_OK) {
        return MANO_ERR_UNSUPPORTED;
    }

    if (tensor->element_count == 0U) {
        *out = NULL;
        *out_count = 0U;
        return MANO_OK;
    }

    if (tensor->element_count > (uint64_t)SIZE_MAX ||
        tensor->element_count > (uint64_t)UINT64_MAX / sizeof(float)) {
        return MANO_ERR_PARSE;
    }

    const uint64_t chunk_elements =
        CHUNK_SIZE - (CHUNK_SIZE % entry.block_elements);

    if (chunk_elements == 0U) {
        return MANO_ERR_PARSE;
    }

    const uint64_t chunk_bytes =
        chunk_elements / entry.block_elements * entry.block_bytes;

    uint64_t absolute = 0U;

    const mano_status_t status =
        tensor_data_start(file_size, data_offset, tensor, &absolute);

    if (status != MANO_OK) {
        return status;
    }

    if (fseek(file, (long)absolute, SEEK_SET) != 0) {
        return MANO_ERR_IO;
    }

    const size_t element_count = (size_t)tensor->element_count;
    float *values = malloc(element_count * sizeof(float));

    if (values == NULL) {
        return MANO_ERR_ALLOC;
    }

    unsigned char *raw = malloc((size_t)chunk_bytes);

    if (raw == NULL) {
        free(values);
        return MANO_ERR_ALLOC;
    }

    mano_dequantizer_t *decoder = mano_dequantizer_create();

    if (decoder == NULL) {
        free(raw);
        free(values);
        return MANO_ERR_ALLOC;
    }

    mano_status_t result = MANO_OK;
    uint64_t done = 0U;
    uint64_t chunks = 0U;

    while (done < tensor->element_count) {
        // Only the probe installed for the calling thread can stop this read.
        if (chunks % CHUNK_CANCEL_STRIDE == 0U &&
            mano_cancel_registry_cancelled(mano_cancel_registry_instance())) {
            result = MANO_ERR_CANCELLED;
            break;
        }

        const uint64_t left = tensor->element_count - done;
        const uint64_t take = left < chunk_elements ? left : chunk_elements;

        const uint64_t take_bytes =
            take / entry.block_elements * entry.block_bytes;

        if (fread(raw, 1U, (size_t)take_bytes, file) != (size_t)take_bytes) {
            result = MANO_ERR_IO;
            break;
        }

        mano_dequantizer_set_output(decoder, values + (size_t)done);

        if (mano_dequantizer_run(decoder, weight_type, raw, take) != MANO_OK) {
            // The bytes decoded fine but the format is not one the dequantizer
            // implements.
            result = MANO_ERR_UNSUPPORTED;
            break;
        }

        done += take;
        ++chunks;
    }

    mano_dequantizer_destroy(decoder);
    free(raw);

    if (result != MANO_OK) {
        free(values);
        return result;
    }

    *out = values;
    *out_count = element_count;
    return MANO_OK;
}
