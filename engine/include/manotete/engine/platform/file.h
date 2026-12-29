#ifndef MANO_ENGINE_PLATFORM_FILE_H
#define MANO_ENGINE_PLATFORM_FILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// A read handle kept open across calls: `file_io_read_range` reopens the file
/// every time, which costs more than the read once a sender streams a file
/// chunk by chunk, so streaming belongs here and one-off reads stay on
/// `file_io_read_range`. The handle is opaque and owns the platform file.
typedef struct mano_file_stream mano_file_stream_t;

/// Opens `path` for reading.
/// @param out Receives the handle only on success; the caller releases it with
/// `mano_file_stream_destroy`.
/// @return OK, ERR_INVALID for a NULL out parameter, ERR_ALLOC when the handle
/// cannot be allocated, ERR_NOT_FOUND when the file is absent, or ERR_IO with
/// `errno` set.
mano_status_t mano_file_stream_open(const char *path, size_t path_size,
                                    mano_file_stream_t **out);

/// Releases `stream`; NULL is a no-op.
void mano_file_stream_destroy(mano_file_stream_t *stream);

/// Reads exactly `out_size` bytes starting at `offset` into `out`.
/// @return OK, ERR_INVALID for a NULL stream or a NULL `out` with a non-zero
/// size, ERR_RANGE when the offset exceeds the platform range or the file ends
/// short, or ERR_IO; the handle stays usable at another offset either way.
mano_status_t mano_file_stream_read_at(mano_file_stream_t *stream,
                                       uint64_t offset, uint8_t *out,
                                       size_t out_size);

/// @param extension Extension with or without the leading dot, matched without
/// ASCII case.
/// @return True when `path` ends with `extension` on a dot boundary; false for
/// an empty extension.
bool mano_file_has_extension(const char *path, size_t path_size,
                             const char *extension, size_t extension_size);

/// The file name of `path` without its directory or extension, for display and
/// stored ids.
/// @return OK and the owned stem, which the caller frees, or ERR_INVALID for a
/// NULL `path` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_file_stem(const char *path, size_t path_size);

/// Joins a directory and one entry with a single `/`, adding the separator only
/// when the directory lacks one; an empty directory yields `name` alone.
/// @return OK and the owned joined path, which the caller frees, or
/// ERR_INVALID for a NULL side with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_file_join(const char *directory, size_t directory_size,
                                  const char *name, size_t name_size);

/// Everything before the last `/` or `\` of `path`, keeping its UTF-8 bytes
/// intact. A path with no separator has no parent and yields empty; a root
/// separator or a drive root keeps itself, so `/a` yields `/` and `C:/a` yields
/// `C:/`.
/// @return OK and the owned parent directory, which the caller frees, or
/// ERR_INVALID for a NULL `path` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_file_parent_path(const char *path, size_t path_size);

/// `path` with every `\` replaced by `/`, the portable form archive entries
/// use.
/// @return OK and the owned generic path, which the caller frees, or
/// ERR_INVALID for a NULL `path` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_file_generic_path(const char *path, size_t path_size);

/// Names a unique hidden sibling of `path` in the same directory, so a staging
/// rename stays on one filesystem where it cannot fail halfway across devices.
/// The shape is `.<name>.tmp_` followed by a 16-character token.
/// @return OK and the owned staging path, which the caller frees, or
/// ERR_INVALID for a NULL `path` with a non-zero size, or ERR_ALLOC when the
/// name cannot be built.
mano_text_result_t mano_file_temp_path(const char *path, size_t path_size);

/// Lowercase hex for temporary suffixes and copied import ids.
/// @param length Token length in characters.
/// @return OK and the owned token, which the caller frees, or ERR_ALLOC.
mano_text_result_t mano_file_random_token(size_t length);

#endif // MANO_ENGINE_PLATFORM_FILE_H
