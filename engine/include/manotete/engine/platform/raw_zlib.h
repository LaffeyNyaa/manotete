#ifndef MANO_ENGINE_PLATFORM_RAW_ZLIB_H
#define MANO_ENGINE_PLATFORM_RAW_ZLIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// One raw zlib transfer: the stream, its single output window and the input
/// wiring both directions share, so inflate and deflate keep the same chunk
/// size and the stream always shuts down through destroy.
typedef struct mano_raw_zlib mano_raw_zlib_t;

/// Creates an idle pump.
/// @return The new handle, or NULL when allocation fails.
mano_raw_zlib_t *mano_raw_zlib_create(void);

/// Ends any open stream and releases `pump`; NULL is a no-op.
void mano_raw_zlib_destroy(mano_raw_zlib_t *pump);

/// Opens the stream to inflate one header-less DEFLATE input.
/// @param pump A handle that has no open stream.
/// @param source The compressed bytes, borrowed without copying until the
/// stream ends or the pump is destroyed.
/// @param source_size Byte count of `source`.
/// @return OK, ERR_INVALID for a NULL pump or NULL `source` with a non-zero
/// size, ERR_STATE when a stream is already open, ERR_RANGE when the input
/// does not fit one zlib input count, or ERR_ALLOC when the inflate state
/// cannot be allocated.
mano_status_t mano_raw_zlib_start_inflate(mano_raw_zlib_t *pump,
                                          const uint8_t *source,
                                          size_t source_size);

/// Opens the stream to produce one header-less DEFLATE output at the best
/// compression level.
/// @param source The input bytes, borrowed under the same rules as inflate.
/// @param source_size Byte count of `source`.
/// @return OK, ERR_INVALID for a NULL pump or NULL `source` with a non-zero
/// size, ERR_STATE when a stream is already open, ERR_RANGE when the input
/// does not fit one zlib input count, or ERR_ALLOC when the deflate state
/// cannot be allocated.
mano_status_t mano_raw_zlib_start_deflate(mano_raw_zlib_t *pump,
                                          const uint8_t *source,
                                          size_t source_size);

/// Runs one zlib step into the pump's output window.
/// @param out_data Receives the bytes this step produced, borrowed from the
/// pump and valid only until the next step or destroy.
/// @param out_size Receives the produced byte count.
/// @param ended Receives true when zlib reached the end of the stream.
/// @return OK when the step made progress or is only waiting for more input,
/// ERR_INVALID for a NULL argument or no open stream, or ERR_STATE when zlib
/// reported a failure; a caller reading input in chunks asks
/// `wants_more_input` after every step and attaches the next chunk with
/// `feed`.
mano_status_t mano_raw_zlib_step(mano_raw_zlib_t *pump,
                                 const uint8_t **out_data, size_t *out_size,
                                 bool *ended);

/// @return True when the last step consumed every input byte while the output
/// window still had room, so the stream waits for input the caller never
/// supplied. For an inflate stream this stops a caller whose whole input was
/// attached from taking a truncated stream for a finished one, and it tells a
/// chunked caller to read the next chunk.
bool mano_raw_zlib_wants_more_input(const mano_raw_zlib_t *pump);

/// @return True when the attached input still holds bytes zlib has not read,
/// which after the stream ends means the payload carried data past its final
/// block.
bool mano_raw_zlib_has_unconsumed_input(const mano_raw_zlib_t *pump);

/// Attaches the next input span to an inflate stream that consumed the
/// previous one, which is how a caller inflates data it reads in chunks.
/// @param pump A handle whose inflate stream has exhausted its input.
/// @param source The next compressed bytes, borrowed under the same rules as
/// start_inflate; an empty span marks the end of the caller's data.
/// @param source_size Byte count of `source`.
/// @return OK, ERR_INVALID for a NULL pump or NULL `source` with a non-zero
/// size, ERR_STATE when no inflate stream is open or input remains unconsumed,
/// or ERR_RANGE when the span does not fit one zlib input count.
mano_status_t mano_raw_zlib_feed(mano_raw_zlib_t *pump, const uint8_t *source,
                                 size_t source_size);

/// Inflates one whole header-less DEFLATE stream into `out`, which must be
/// sized to the exact decompressed length.
/// @param source The compressed bytes.
/// @param source_size Byte count of `source`.
/// @param out The destination; the stream must end exactly at its end, with no
/// byte of `out` left unwritten and no compressed byte left unconsumed.
/// @param out_size Byte capacity of `out`.
/// @param written Receives the decompressed length, which equals `out_size` on
/// success; never written on failure.
/// @return OK, ERR_INVALID for a NULL argument or a NULL `source`/`out` with a
/// non-zero size, ERR_PARSE for a truncated, corrupt or trailing-byte stream
/// or a length mismatch, ERR_RANGE when the input does not fit one zlib input
/// count, or ERR_ALLOC.
mano_status_t mano_raw_zlib_inflate_span(const uint8_t *source,
                                         size_t source_size, uint8_t *out,
                                         size_t out_size, size_t *written);

/// Inflates one whole header-less DEFLATE stream, the raw form inside a ZIP
/// entry and the form the build-time embed scripts compress text tables with.
/// @param source The compressed bytes; an empty span is accepted only with an
/// `expected_size` of zero.
/// @param source_size Byte count of `source`.
/// @param expected_size The exact decompressed length the caller expects.
/// @return OK and the owned decompressed bytes, which the caller frees, or
/// ERR_PARSE for a malformed, trailing or truncated stream, ERR_RANGE when it
/// decodes past the promised size, ERR_ALLOC when the output cannot be
/// allocated, or ERR_INVALID for a NULL `source` with a non-zero size.
mano_bytes_result_t mano_raw_zlib_inflate(const uint8_t *source,
                                          size_t source_size,
                                          size_t expected_size);

/// Compresses `source` into one whole header-less DEFLATE stream, the
/// counterpart of `mano_raw_zlib_inflate`.
/// @param source The bytes to compress; an empty input yields the two-byte
/// empty stream.
/// @param source_size Byte count of `source`.
/// @return OK and the owned compressed bytes, which the caller frees, or
/// ERR_RANGE when the input does not fit one zlib window count, ERR_ALLOC when
/// the output cannot be grown, ERR_STATE when the stream stops making
/// progress, or ERR_INVALID for a NULL `source` with a non-zero size.
mano_bytes_result_t mano_raw_zlib_deflate(const uint8_t *source,
                                          size_t source_size);

/// @return The CRC-32 value that continues `state` over `size` bytes at `data`,
/// the same polynomial ZIP records for each entry; start from zero. Exposed
/// here because the checksum belongs to zlib and keeps the rest of the module
/// free of third-party headers.
uint32_t mano_raw_zlib_crc32(uint32_t state, const uint8_t *data, size_t size);

#endif // MANO_ENGINE_PLATFORM_RAW_ZLIB_H
