#ifndef MANO_INFERENCE_MODEL_GGUF_H
#define MANO_INFERENCE_MODEL_GGUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/model/gguf_types.h"
#include "manotete/inference/status.h"

/// A read-only view of one GGUF container (versions 2 and 3). Metadata and the
/// tensor directory are parsed when the container opens; tensor payloads are
/// read on demand through this handle. The tokenizer borrows the handle to pick
/// its vocabulary out of the metadata, so the container outlives it.
typedef struct mano_gguf mano_gguf_t;

/// @param path Path handed to the platform's open call, so it must be
/// NUL-terminated.
/// @return The parsed container, or NULL when the file cannot be opened or the
/// container cannot be allocated.
mano_gguf_t *mano_gguf_create(const char *path);

/// Releases the container and every view it handed out; NULL is a no-op.
void mano_gguf_destroy(mano_gguf_t *gguf);

/// @return The value stored under `key`, borrowed from the container, or NULL
/// when the key is absent.
const mano_gguf_value_t *mano_gguf_value(const mano_gguf_t *gguf,
                                         const char *key, size_t key_size);

/// Reads an integer metadata value.
/// @param out Receives the value when this returns OK.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_NOT_FOUND when the key
/// is absent or holds another type.
mano_status_t mano_gguf_read_int64(const mano_gguf_t *gguf, const char *key,
                                   size_t key_size, int64_t *out);

/// Reads a string metadata value. A stored string is borrowed and stays valid
/// while the container lives.
mano_status_t mano_gguf_read_text(const mano_gguf_t *gguf, const char *key,
                                  size_t key_size, const char **out_text);

/// Reads a boolean metadata value; a stored byte is false only when zero.
mano_status_t mano_gguf_read_bool(const mano_gguf_t *gguf, const char *key,
                                  size_t key_size, bool *out);

/// Reads a numeric array as the raw little-endian bytes the file stores.
/// @param out_data Receives the borrowed bytes of `out_size` bytes, valid while
/// the container lives.
mano_status_t mano_gguf_read_number_array(const mano_gguf_t *gguf,
                                          const char *key, size_t key_size,
                                          const unsigned char **out_data,
                                          size_t *out_size);

/// Walks the elements of a string array metadata value.
/// @param out_first Receives the first chained element, borrowed, or NULL when
/// the array is empty.
/// @return OK, or ERR_NOT_FOUND when the key is absent or is not a string
/// array.
mano_status_t mano_gguf_read_string_array(const mano_gguf_t *gguf,
                                          const char *key, size_t key_size,
                                          const mano_gguf_value_t **out_first);

/// @return How many tensors the directory holds.
size_t mano_gguf_tensor_count(const mano_gguf_t *gguf);

/// @return The tensor at `index`, borrowed, or NULL past the end.
const mano_gguf_tensor_t *mano_gguf_tensor_at(const mano_gguf_t *gguf,
                                              size_t index);

/// Looks a tensor up by name.
/// @param out_index Receives the directory index when this returns OK.
/// @return OK, or ERR_NOT_FOUND when no tensor bears that name.
mano_status_t mano_gguf_find_tensor(const mano_gguf_t *gguf, const char *name,
                                    size_t name_size, size_t *out_index);

/// Reads the stored bytes of one tensor into a caller buffer of exactly
/// `tensor->byte_size` bytes.
mano_status_t mano_gguf_read_tensor(const mano_gguf_t *gguf,
                                    const mano_gguf_tensor_t *tensor,
                                    void *buffer, size_t buffer_size);

/// Reads one tensor and dequantizes it into single precision values.
/// @param out Receives `tensor->element_count` floats the caller frees with
/// `free`.
mano_status_t mano_gguf_read_tensor_float(const mano_gguf_t *gguf,
                                          const mano_gguf_tensor_t *tensor,
                                          float **out, size_t *out_count);

/// @param out Receives how one storage type packs its elements.
/// @return OK, or ERR_UNSUPPORTED for a type this build cannot decode.
mano_status_t mano_gguf_type_info(uint32_t type, mano_ggml_type_info_t *out);

#endif // MANO_INFERENCE_MODEL_GGUF_H
