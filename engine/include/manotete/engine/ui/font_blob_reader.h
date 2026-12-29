#ifndef MANO_ENGINE_UI_FONT_BLOB_READER_H
#define MANO_ENGINE_UI_FONT_BLOB_READER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/font_set.h"

/// Reads one font file into the shared blob every rasterizer opens its faces
/// on, so two roles that name the same file read those bytes once.
/// @param path Font file to read; may be empty, which yields no blob.
/// @param path_size Byte length of `path`.
/// @param required Whether losing the file leaves the interface with no text at
/// all, which is reported as an error instead of a degradation.
/// @param out Receives the blob, allocated by the callee; it is left NULL when
/// the file is missing, empty or unreadable. The caller releases it with
/// `mano_font_blob_release`.
/// @return OK even when the file could not be read, or ERR_ALLOC when the bytes
/// cannot be kept.
mano_status_t mano_font_blob_read(const char *path, size_t path_size,
                                  bool required, mano_font_blob_t **out);

/// Releases a blob this reader produced; NULL is a no-op.
void mano_font_blob_release(mano_font_blob_t *blob);

#endif // MANO_ENGINE_UI_FONT_BLOB_READER_H
