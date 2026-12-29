#ifndef MANO_INFERENCE_MODEL_GGUF_STATE_H
#define MANO_INFERENCE_MODEL_GGUF_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "manotete/inference/model/gguf_types.h"
#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/status.h"

/// A cursor over one representation file that stops at the first format or
/// allocation failure, so a parse step only has to inspect the sticky status.
/// Private to the model layer: it lets `gguf.c` assemble the metadata and
/// tensor directories while `gguf_state.c` owns the decoding primitives and
/// their bounds.
typedef struct mano_gguf_reader {
    FILE *file;
    uint64_t remaining;
    mano_status_t status;
} mano_gguf_reader_t;

/// @param file Open representation file, positioned at the first byte.
/// @param file_size Total file length in bytes.
void mano_gguf_reader_init(mano_gguf_reader_t *reader, FILE *file,
                           uint64_t file_size);

/// Reads `size` bytes, failing once the file remainder runs out.
void mano_gguf_reader_bytes(mano_gguf_reader_t *reader, void *dst,
                            uint64_t size);

/// @return The next little-endian 32-bit integer, or zero once failed.
uint32_t mano_gguf_reader_u32(mano_gguf_reader_t *reader);

/// @return The next little-endian 64-bit integer, or zero once failed.
uint64_t mano_gguf_reader_u64(mano_gguf_reader_t *reader);

/// Reads a length-prefixed string into a fresh NUL-terminated buffer; the
/// terminator lets a stored text be handed back as a plain C string.
/// @param text Receives the buffer, or NULL on failure.
/// @param size Receives the byte length without the terminator.
void mano_gguf_reader_text(mano_gguf_reader_t *reader, char **text,
                           size_t *size);

/// Reads one metadata value type tag.
/// @param out Receives the type when this returns true.
/// @return False when the tag is out of range or reading failed.
bool mano_gguf_reader_type(mano_gguf_reader_t *reader, mano_gguf_type_t *out);

/// Decodes one metadata value of `type` into a zeroed value struct.
/// @param depth Current array nesting, bounded by the reader's limit.
/// @param value Receives the decoded value; release it with
/// `mano_gguf_reader_value_clear`.
void mano_gguf_reader_value(mano_gguf_reader_t *reader, mano_gguf_type_t type,
                            uint32_t depth, mano_gguf_value_t *value);

/// Releases the buffers a value owns and zeroes it; NULL is a no-op.
void mano_gguf_reader_value_clear(mano_gguf_value_t *value);

/// Reads the stored bytes of one tensor out of the container's open file.
/// @param file Open representation file, positioned anywhere.
/// @param file_size Total file length in bytes.
/// @param data_offset Offset where the payload section starts.
/// @param tensor Directory entry naming the tensor to read.
/// @param buffer Caller buffer of exactly `tensor->byte_size` bytes.
/// @param buffer_size Size of `buffer` in bytes.
/// @return OK, ERR_INVALID for a NULL argument, ERR_RANGE when the buffer size
/// disagrees with the tensor, ERR_PARSE when the payload lies outside the
/// file, or ERR_IO when seeking or reading fails.
mano_status_t mano_gguf_state_read_tensor(FILE *file, uint64_t file_size,
                                          uint64_t data_offset,
                                          const mano_gguf_tensor_t *tensor,
                                          void *buffer, size_t buffer_size);

/// Reads one tensor in chunks and dequantizes it into single precision.
/// @param file Open representation file, positioned anywhere.
/// @param file_size Total file length in bytes.
/// @param data_offset Offset where the payload section starts.
/// @param tensor Directory entry naming the tensor to read.
/// @param out Receives `tensor->element_count` floats the caller frees with
/// `free`, or NULL when the tensor holds no elements.
/// @param out_count Receives the element count.
/// @return OK, ERR_INVALID for a NULL argument, ERR_UNSUPPORTED for a storage
/// type this build cannot decode, ERR_CANCELLED when the probe stops the read,
/// or the status of the underlying read (ERR_ALLOC, ERR_PARSE, ERR_IO).
mano_status_t mano_gguf_state_read_tensor_float(
    FILE *file, uint64_t file_size, uint64_t data_offset,
    const mano_gguf_tensor_t *tensor, float **out, size_t *out_count);

/// Maps a GGML storage type id onto the packed weight format that keeps it.
/// @param type Raw GGML type id from the tensor directory.
/// @param out Receives the matching weight format.
/// @return OK, or ERR_UNSUPPORTED for a storage type the weight layer cannot
/// keep.
mano_status_t mano_gguf_state_weight_type(uint32_t type,
                                          mano_weight_type_t *out);

#endif // MANO_INFERENCE_MODEL_GGUF_STATE_H
