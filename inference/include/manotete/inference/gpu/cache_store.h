#ifndef MANO_INFERENCE_GPU_CACHE_STORE_H
#define MANO_INFERENCE_GPU_CACHE_STORE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"

/// @return An owned NUL-terminated user cache directory for shader binaries,
/// or NULL when it cannot be resolved.
char *mano_infer_cache_store_directory(void);

/// @param path NUL-terminated directory to create, including its parents.
/// @return OK when the directory exists afterwards, ERR_INVALID for a NULL or
/// empty path, ERR_ALLOC when the path cannot be converted, or ERR_IO.
mano_status_t mano_infer_cache_store_make_directory(const char *path);

/// Reads a whole file into an owned byte block.
/// @param path NUL-terminated file to read.
/// @param out_data Receives a `malloc`ed block the caller releases with `free`;
/// NULL on failure.
/// @param out_size Receives the byte count, zero on failure.
/// @return OK when the whole file was read, ERR_NOT_FOUND when the file is
/// missing, ERR_INVALID for NULL arguments, ERR_ALLOC or ERR_IO otherwise.
mano_status_t mano_infer_cache_store_read(const char *path, uint8_t **out_data,
                                          size_t *out_size);

/// Writes the bytes beside the target and renames them over it, so a crash
/// mid-write leaves the old file intact instead of a truncated one.
/// @param path NUL-terminated target file path.
/// @param data Bytes to write; may be NULL when `size` is zero.
/// @param size Number of bytes to write.
/// @return OK when the replacement succeeded, ERR_INVALID for NULL arguments,
/// ERR_ALLOC or ERR_IO otherwise.
mano_status_t mano_infer_cache_store_write(const char *path, const void *data,
                                           size_t size);

#endif // MANO_INFERENCE_GPU_CACHE_STORE_H
