#ifndef MANO_TOOLS_EMBED_COMMON_H
#define MANO_TOOLS_EMBED_COMMON_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/tools/embed/deflate.h"
#include "manotete/tools/embed/embed_types.h"

/// Shared helpers of the two build-time embedders: file I/O, C escaping,
/// byte-table formatting, DEFLATE compression with a round-trip self-check
/// and content-aware file writing.

/// Read a whole file. The data is NUL-terminated for text use; `size`
/// excludes the terminator. Ownership passes to the caller with free().
mano_embed_bytes_result_t mano_embed_read_file(const char *path);

/// Write `data` to `path` only when its bytes differ, so unchanged inputs
/// never retrigger recompilation. Returns MANO_EMBED_OK on success.
mano_embed_status_t mano_embed_write_if_changed(const char *path,
                                                const char *data, size_t size);

/// Append a NUL-terminated text to `out` escaped as one C string literal
/// including the surrounding quotes. Non-ASCII bytes pass through unchanged
/// so UTF-8 stays verbatim.
mano_deflate_status_t mano_embed_append_c_string(mano_deflate_buffer_t *out,
                                                 const char *text);

/// Append a byte range as a C initializer body: 16 bytes per row, four-space
/// indent, one trailing comma per row. An empty range emits one 0x00 row.
mano_deflate_status_t mano_embed_append_byte_array(mano_deflate_buffer_t *out,
                                                   const uint8_t *data,
                                                   size_t size);

/// Compress `source` as a raw DEFLATE stream, then decompress the result and
/// refuse anything that does not round-trip to the original bytes.
mano_embed_bytes_result_t mano_embed_compress(const uint8_t *source,
                                              size_t size);

#endif // MANO_TOOLS_EMBED_COMMON_H
