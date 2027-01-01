#include "manotete/inference/model/gguf.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/model/gguf_state.h"
#include "manotete/inference/model/gguf_state_types.h"
#include "manotete/inference/model/gguf_types.h"

static const char ALIGNMENT_KEY[] = "general.alignment";
static const char GGUF_MAGIC[4] = {'G', 'G', 'U', 'F'};
static const uint64_t DEFAULT_ALIGNMENT = 32U;
// Key length prefix, one key byte, value type tag, and the smallest value.
static const uint64_t MIN_KV_ENTRY_BYTES = 14U;
// Name length prefix, dimension count, one dimension, type tag, and offset.
static const uint64_t MIN_TENSOR_ENTRY_BYTES = 32U;
static const uint32_t MAX_DIMS = 4U;
static const uint64_t TENSOR_CANCEL_STRIDE = 64U;

struct mano_gguf {
    FILE *file;
    uint64_t file_size;
    uint64_t data_offset;
    mano_gguf_kv_entry_t *kvs;
    size_t kv_count;
    mano_gguf_tensor_t *tensors;
    size_t tensor_count;
};

static bool checked_add_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (a > UINT64_MAX - b) {
        return false;
    }

    *out = a + b;
    return true;
}

static bool checked_mul_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (a != 0U && b > UINT64_MAX / a) {
        return false;
    }

    *out = a * b;
    return true;
}

static bool checked_pad_u64(uint64_t value, uint64_t alignment, uint64_t *out) {
    uint64_t sum = 0U;

    if (!checked_add_u64(value, alignment - 1U, &sum)) {
        return false;
    }

    *out = sum & ~(alignment - 1U);
    return true;
}

static void gguf_release(mano_gguf_t *gguf) {
    if (gguf == NULL) {
        return;
    }

    for (size_t i = 0U; i < gguf->kv_count; ++i) {
        free(gguf->kvs[i].key);
        mano_gguf_reader_value_clear(&gguf->kvs[i].value);
    }

    free(gguf->kvs);

    for (size_t i = 0U; i < gguf->tensor_count; ++i) {
        free(gguf->tensors[i].name);
    }

    free(gguf->tensors);

    if (gguf->file != NULL) {
        (void)fclose(gguf->file);
    }

    free(gguf);
}

static FILE *open_binary_file(const char *path) {
#if defined(_WIN32)
    FILE *file = NULL;

    if (fopen_s(&file, path, "rb") != 0) {
        return NULL;
    }

    return file;
#else
    return fopen(path, "rb");
#endif
}

// The file length is measured up front because every bounds check below is
// against it; a file past LONG_MAX cannot be addressed with plain fseek.
static bool file_length(FILE *file, uint64_t *out) {
    if (fseek(file, 0L, SEEK_END) != 0) {
        return false;
    }

    const long length = ftell(file);

    if (length < 0 || fseek(file, 0L, SEEK_SET) != 0) {
        return false;
    }

    *out = (uint64_t)length;
    return true;
}

static bool key_exists_before(const mano_gguf_kv_entry_t *entries, size_t limit,
                              const char *key, size_t key_size) {
    for (size_t i = 0U; i < limit; ++i) {
        if (entries[i].key_size == key_size &&
            memcmp(entries[i].key, key, key_size) == 0) {
            return true;
        }
    }

    return false;
}

static bool tensor_name_exists_before(const mano_gguf_tensor_t *tensors,
                                      size_t limit, const char *name,
                                      size_t name_size) {
    for (size_t i = 0U; i < limit; ++i) {
        if (tensors[i].name_size == name_size &&
            memcmp(tensors[i].name, name, name_size) == 0) {
            return true;
        }
    }

    return false;
}

// Every entry's length prefix counts against the bytes left, so a count that
// cannot possibly fit is rejected before any allocation happens.
static mano_status_t kvs_read(mano_gguf_reader_t *reader, mano_gguf_t *gguf,
                              uint64_t count) {
    if (count > reader->remaining / MIN_KV_ENTRY_BYTES) {
        return MANO_ERR_PARSE;
    }

    if (count > (uint64_t)(SIZE_MAX / sizeof(mano_gguf_kv_entry_t))) {
        return MANO_ERR_ALLOC;
    }

    if (count != 0U) {
        gguf->kvs = calloc((size_t)count, sizeof *gguf->kvs);

        if (gguf->kvs == NULL) {
            return MANO_ERR_ALLOC;
        }
    }

    for (uint64_t i = 0U; i < count; ++i) {
        mano_gguf_kv_entry_t *entry = &gguf->kvs[i];

        // The count covers a partially parsed entry so cleanup releases it.
        gguf->kv_count = (size_t)i + 1U;
        mano_gguf_reader_text(reader, &entry->key, &entry->key_size);

        if (reader->status != MANO_OK) {
            return reader->status;
        }

        if (entry->key_size == 0U ||
            key_exists_before(gguf->kvs, (size_t)i, entry->key,
                              entry->key_size)) {
            return MANO_ERR_PARSE;
        }

        mano_gguf_type_t type = MANO_GGUF_TYPE_UINT8;

        mano_gguf_reader_type(reader, &type);

        if (reader->status != MANO_OK) {
            return reader->status;
        }

        mano_gguf_reader_value(reader, type, 0U, &entry->value);

        if (reader->status != MANO_OK) {
            return reader->status;
        }
    }

    return MANO_OK;
}

static mano_status_t tensors_read(mano_gguf_reader_t *reader, mano_gguf_t *gguf,
                                  uint64_t alignment, uint64_t count) {
    if (count > reader->remaining / MIN_TENSOR_ENTRY_BYTES) {
        return MANO_ERR_PARSE;
    }

    if (count > (uint64_t)(SIZE_MAX / sizeof(mano_gguf_tensor_t))) {
        return MANO_ERR_ALLOC;
    }

    if (count != 0U) {
        gguf->tensors = calloc((size_t)count, sizeof *gguf->tensors);

        if (gguf->tensors == NULL) {
            return MANO_ERR_ALLOC;
        }
    }

    uint64_t expected_offset = 0U;

    for (uint64_t i = 0U; i < count; ++i) {
        if (i % TENSOR_CANCEL_STRIDE == 0U &&
            mano_cancel_registry_cancelled(mano_cancel_registry_instance())) {
            return MANO_ERR_CANCELLED;
        }

        mano_gguf_tensor_t *entry = &gguf->tensors[i];

        // The count covers a partially parsed entry so cleanup releases it.
        gguf->tensor_count = (size_t)i + 1U;
        mano_gguf_reader_text(reader, &entry->name, &entry->name_size);

        if (reader->status != MANO_OK) {
            return reader->status;
        }

        if (tensor_name_exists_before(gguf->tensors, (size_t)i, entry->name,
                                      entry->name_size)) {
            return MANO_ERR_PARSE;
        }

        const uint32_t dim_count = mano_gguf_reader_u32(reader);

        if (reader->status != MANO_OK) {
            return reader->status;
        }

        if (dim_count == 0U || dim_count > MAX_DIMS) {
            return MANO_ERR_PARSE;
        }

        for (uint32_t j = 0U; j < MAX_DIMS; ++j) {
            entry->dims[j] = 1U;

            if (j < dim_count) {
                entry->dims[j] = mano_gguf_reader_u64(reader);

                if (reader->status != MANO_OK) {
                    return reader->status;
                }
            }
        }

        const uint32_t type_raw = mano_gguf_reader_u32(reader);

        if (reader->status != MANO_OK) {
            return reader->status;
        }

        mano_ggml_type_info_t info;

        if (mano_gguf_type_info(type_raw, &info) != MANO_OK) {
            return MANO_ERR_UNSUPPORTED;
        }

        if (info.block_elements > 1U &&
            entry->dims[0] % info.block_elements != 0U) {
            return MANO_ERR_PARSE;
        }

        uint64_t element_count = 1U;

        for (size_t j = 0U; j < (size_t)MAX_DIMS; ++j) {
            if (!checked_mul_u64(element_count, entry->dims[j],
                                 &element_count)) {
                return MANO_ERR_PARSE;
            }
        }

        uint64_t byte_size = 0U;

        if (!checked_mul_u64(element_count / info.block_elements,
                             info.block_bytes, &byte_size)) {
            return MANO_ERR_PARSE;
        }

        entry->offset = mano_gguf_reader_u64(reader);

        if (reader->status != MANO_OK) {
            return reader->status;
        }

        // The file stores payloads back to back with alignment padding only.
        if (entry->offset != expected_offset) {
            return MANO_ERR_PARSE;
        }

        uint64_t padded_size = 0U;

        if (!checked_pad_u64(byte_size, alignment, &padded_size) ||
            !checked_add_u64(expected_offset, padded_size, &expected_offset)) {
            return MANO_ERR_PARSE;
        }

        entry->dim_count = dim_count;
        entry->type = type_raw;
        entry->byte_size = byte_size;
        entry->element_count = element_count;
    }

    return MANO_OK;
}

static bool is_integer_type(mano_gguf_type_t type) {
    switch (type) {
    case MANO_GGUF_TYPE_UINT8:
    case MANO_GGUF_TYPE_INT8:
    case MANO_GGUF_TYPE_UINT16:
    case MANO_GGUF_TYPE_INT16:
    case MANO_GGUF_TYPE_UINT32:
    case MANO_GGUF_TYPE_INT32:
    case MANO_GGUF_TYPE_UINT64:
    case MANO_GGUF_TYPE_INT64:
        return true;

    default:
        return false;
    }
}

// Tensor entries are borrowed from the directory, so a pointer outside it, or
// misaligned inside it, is rejected before it reaches the file offset maths.
static bool tensor_in_directory(const mano_gguf_t *gguf,
                                const mano_gguf_tensor_t *tensor) {
    if (gguf->tensors == NULL || tensor == NULL) {
        return false;
    }

    const uintptr_t base = (uintptr_t)gguf->tensors;
    const uintptr_t address = (uintptr_t)tensor;

    const uintptr_t span =
        (uintptr_t)(gguf->tensor_count * sizeof(*gguf->tensors));

    return address >= base && address - base < span &&
           (address - base) % sizeof(*gguf->tensors) == 0U;
}

mano_gguf_t *mano_gguf_create(const char *path) {
    if (path == NULL) {
        return NULL;
    }

    FILE *file = open_binary_file(path);

    if (file == NULL) {
        return NULL;
    }

    mano_gguf_t *gguf = calloc(1U, sizeof *gguf);

    if (gguf == NULL) {
        (void)fclose(file);
        return NULL;
    }

    gguf->file = file;

    if (!file_length(file, &gguf->file_size)) {
        gguf_release(gguf);
        return NULL;
    }

    mano_gguf_reader_t reader;

    mano_gguf_reader_init(&reader, file, gguf->file_size);

    char magic[4] = {0};

    mano_gguf_reader_bytes(&reader, magic, sizeof magic);

    if (reader.status == MANO_OK &&
        memcmp(magic, GGUF_MAGIC, sizeof magic) != 0) {
        gguf_release(gguf);
        return NULL;
    }

    // Version 1 laid out metadata differently; anything past 3 is unknown.
    const uint32_t version = mano_gguf_reader_u32(&reader);

    if (reader.status != MANO_OK || (version != 2U && version != 3U)) {
        gguf_release(gguf);
        return NULL;
    }

    const uint64_t tensor_total = mano_gguf_reader_u64(&reader);
    const uint64_t kv_total = mano_gguf_reader_u64(&reader);

    if (reader.status != MANO_OK) {
        gguf_release(gguf);
        return NULL;
    }

    mano_status_t status = kvs_read(&reader, gguf, kv_total);

    if (status != MANO_OK) {
        gguf_release(gguf);
        return NULL;
    }

    uint64_t alignment = DEFAULT_ALIGNMENT;

    const mano_gguf_value_t *alignment_value =
        mano_gguf_value(gguf, ALIGNMENT_KEY, sizeof(ALIGNMENT_KEY) - 1U);

    if (alignment_value != NULL) {
        if (alignment_value->type != MANO_GGUF_TYPE_UINT32) {
            gguf_release(gguf);
            return NULL;
        }

        alignment = (uint64_t)alignment_value->scalar;
    }

    // The payload is aligned by masking, so the alignment must be a non-zero
    // power of two.
    if (alignment == 0U || (alignment & (alignment - 1U)) != 0U) {
        gguf_release(gguf);
        return NULL;
    }

    status = tensors_read(&reader, gguf, alignment, tensor_total);

    if (status != MANO_OK) {
        gguf_release(gguf);
        return NULL;
    }

    const uint64_t directory_end = gguf->file_size - reader.remaining;

    if (!checked_pad_u64(directory_end, alignment, &gguf->data_offset)) {
        gguf_release(gguf);
        return NULL;
    }

    mano_log_sink_record_text(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                              MANO_LOG_STAGE_GGUF_PARSED, path, strlen(path));

    return gguf;
}

void mano_gguf_destroy(mano_gguf_t *gguf) { gguf_release(gguf); }

const mano_gguf_value_t *mano_gguf_value(const mano_gguf_t *gguf,
                                         const char *key, size_t key_size) {
    if (gguf == NULL || key == NULL) {
        return NULL;
    }

    for (size_t i = 0U; i < gguf->kv_count; ++i) {
        const mano_gguf_kv_entry_t *entry = &gguf->kvs[i];

        if (entry->key_size == key_size &&
            memcmp(entry->key, key, key_size) == 0) {
            return &entry->value;
        }
    }

    return NULL;
}

mano_status_t mano_gguf_read_int64(const mano_gguf_t *gguf, const char *key,
                                   size_t key_size, int64_t *out) {
    if (gguf == NULL || key == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_gguf_value_t *value = mano_gguf_value(gguf, key, key_size);

    if (value == NULL || !is_integer_type(value->type)) {
        return MANO_ERR_NOT_FOUND;
    }

    *out = value->scalar;
    return MANO_OK;
}

mano_status_t mano_gguf_read_text(const mano_gguf_t *gguf, const char *key,
                                  size_t key_size, const char **out_text) {
    if (gguf == NULL || key == NULL || out_text == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_gguf_value_t *value = mano_gguf_value(gguf, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_STRING) {
        return MANO_ERR_NOT_FOUND;
    }

    *out_text = value->text;
    return MANO_OK;
}

mano_status_t mano_gguf_read_bool(const mano_gguf_t *gguf, const char *key,
                                  size_t key_size, bool *out) {
    if (gguf == NULL || key == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_gguf_value_t *value = mano_gguf_value(gguf, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_BOOL) {
        return MANO_ERR_NOT_FOUND;
    }

    *out = value->scalar != 0;
    return MANO_OK;
}

mano_status_t mano_gguf_read_number_array(const mano_gguf_t *gguf,
                                          const char *key, size_t key_size,
                                          const unsigned char **out_data,
                                          size_t *out_size) {
    if (gguf == NULL || key == NULL || out_data == NULL || out_size == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_gguf_value_t *value = mano_gguf_value(gguf, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_ARRAY ||
        value->element_type == MANO_GGUF_TYPE_STRING ||
        value->element_type == MANO_GGUF_TYPE_ARRAY) {
        return MANO_ERR_NOT_FOUND;
    }

    *out_data = value->packed;
    *out_size = value->packed_size;
    return MANO_OK;
}

mano_status_t mano_gguf_read_string_array(const mano_gguf_t *gguf,
                                          const char *key, size_t key_size,
                                          const mano_gguf_value_t **out_first) {
    if (gguf == NULL || key == NULL || out_first == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_gguf_value_t *value = mano_gguf_value(gguf, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_ARRAY ||
        value->element_type != MANO_GGUF_TYPE_STRING) {
        return MANO_ERR_NOT_FOUND;
    }

    *out_first = value->elements;
    return MANO_OK;
}

size_t mano_gguf_tensor_count(const mano_gguf_t *gguf) {
    return gguf == NULL ? 0U : gguf->tensor_count;
}

const mano_gguf_tensor_t *mano_gguf_tensor_at(const mano_gguf_t *gguf,
                                              size_t index) {
    if (gguf == NULL || index >= gguf->tensor_count) {
        return NULL;
    }

    return &gguf->tensors[index];
}

mano_status_t mano_gguf_find_tensor(const mano_gguf_t *gguf, const char *name,
                                    size_t name_size, size_t *out_index) {
    if (gguf == NULL || name == NULL || out_index == NULL) {
        return MANO_ERR_INVALID;
    }

    for (size_t i = 0U; i < gguf->tensor_count; ++i) {
        const mano_gguf_tensor_t *entry = &gguf->tensors[i];

        if (entry->name_size == name_size &&
            (name_size == 0U || memcmp(entry->name, name, name_size) == 0)) {
            *out_index = i;
            return MANO_OK;
        }
    }

    return MANO_ERR_NOT_FOUND;
}

mano_status_t mano_gguf_read_tensor(const mano_gguf_t *gguf,
                                    const mano_gguf_tensor_t *tensor,
                                    void *buffer, size_t buffer_size) {
    if (gguf == NULL || !tensor_in_directory(gguf, tensor)) {
        return MANO_ERR_INVALID;
    }

    return mano_gguf_state_read_tensor(gguf->file, gguf->file_size,
                                       gguf->data_offset, tensor, buffer,
                                       buffer_size);
}

mano_status_t mano_gguf_read_tensor_float(const mano_gguf_t *gguf,
                                          const mano_gguf_tensor_t *tensor,
                                          float **out, size_t *out_count) {
    if (gguf == NULL || !tensor_in_directory(gguf, tensor) || out == NULL ||
        out_count == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_gguf_state_read_tensor_float(
        gguf->file, gguf->file_size, gguf->data_offset, tensor, out, out_count);
}
