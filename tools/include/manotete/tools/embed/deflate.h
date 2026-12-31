#ifndef MANO_TOOLS_EMBED_DEFLATE_H
#define MANO_TOOLS_EMBED_DEFLATE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/tools/embed/deflate_types.h"

/// Initialize an empty buffer. Returns MANO_DEFLATE_ALLOC on OOM.
mano_deflate_status_t mano_deflate_buffer_init(mano_deflate_buffer_t *buffer);

/// Release the buffer's storage and reset it to empty.
void mano_deflate_buffer_free(mano_deflate_buffer_t *buffer);

/// Append one byte. Returns MANO_DEFLATE_ALLOC on OOM.
mano_deflate_status_t
mano_deflate_buffer_append_byte(mano_deflate_buffer_t *buffer, uint8_t byte);

/// Append a NUL-terminated text without its terminator. Returns
/// MANO_DEFLATE_ALLOC on OOM.
mano_deflate_status_t
mano_deflate_buffer_append_text(mano_deflate_buffer_t *buffer,
                                const char *text);

/// Compress `source` as one raw DEFLATE stream (fixed Huffman with greedy
/// LZ77 matching over a 32 KiB window) appended to `out`. The stream carries
/// no zlib header or Adler trailer. Returns MANO_DEFLATE_ALLOC on OOM.
mano_deflate_status_t mano_deflate_compress(const uint8_t *source,
                                            size_t source_size,
                                            mano_deflate_buffer_t *out);

/// Decompress one raw DEFLATE stream appended to `out`, validating both
/// Huffman block forms and stored blocks. Returns MANO_DEFLATE_CORRUPT when
/// the stream is malformed or truncated.
mano_deflate_status_t mano_deflate_decompress(const uint8_t *source,
                                              size_t source_size,
                                              mano_deflate_buffer_t *out);

#endif // MANO_TOOLS_EMBED_DEFLATE_H
