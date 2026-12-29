#ifndef MANO_ENGINE_PLATFORM_DIGEST_MEMO_H
#define MANO_ENGINE_PLATFORM_DIGEST_MEMO_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/sha256_digest_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/digest_memo_types.h"

/// Size in bytes of the on-disk record `encode` writes, so a caller can size
/// its buffer without repeating the layout. The record is a 12-byte magic, a
/// 32-bit revision, the file size, the modification time and the digest.
#define MANO_DIGEST_MEMO_RECORD_SIZE 64U

/// @return The memo file name for `path`: the SHA-256 of the path itself in 64
/// lowercase hexadecimal characters plus `.bin`. The name depends on nothing
/// but the path, so two sessions agree on it and the name never collides with a
/// real file of the library.
/// @param path Borrowed path bytes; they are hashed as-is, so the same path
/// spelled two ways names two memos.
/// @param path_size Byte count of `path`.
/// @return OK and the owned name, which the caller frees, or ERR_INVALID for a
/// NULL `path` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_digest_memo_file_name(const char *path,
                                              size_t path_size);

/// Writes `entry` as one little-endian record.
/// @param entry Entry to write; must not be NULL.
/// @param out Destination buffer, which must hold exactly
/// `MANO_DIGEST_MEMO_RECORD_SIZE` bytes: a shorter buffer
/// could not hold the record and a longer one would leave bytes a decoder
/// rejects.
/// @param out_size Byte capacity of `out`.
/// @param written Receives the number of bytes written.
/// @return OK, ERR_INVALID for a NULL entry, data pointer or `written`,
/// ERR_RANGE when `out_size` is not the record size, or ERR_ALLOC.
mano_status_t mano_digest_memo_encode(const mano_digest_memo_entry_t *entry,
                                      uint8_t *out, size_t out_size,
                                      size_t *written);

/// Reads one record `encode` wrote.
/// @param data Bytes to read; NULL is an invalid call, not a parse failure.
/// @param size Byte count, which must be the record size.
/// @param out Receives the entry only on success; untouched otherwise.
/// @return OK, ERR_INVALID for a NULL `data` or `out`, or ERR_PARSE when the
/// length, magic or revision is not the one this build writes, so a record from
/// another version is recomputed instead of mistrusted halfway.
mano_status_t mano_digest_memo_decode(const uint8_t *data, size_t size,
                                      mano_digest_memo_entry_t *out);

/// Remembers file digests on disk so a large model nobody has touched is
/// hashed once per machine instead of once per session. The handle is opaque
/// and owns its directory path and its session cache; it is not shared between
/// threads.
typedef struct mano_digest_memo mano_digest_memo_t;

/// Opens the memos kept in `directory`, creating it when it is missing. A
/// directory that cannot be created only disables the on-disk layer: every
/// digest is still computed, so a read-only install keeps working.
/// @param directory Borrowed directory path, copied into the handle.
/// @param directory_size Byte count of `directory`.
/// @param out Receives the handle only on success; the caller releases it with
/// `mano_digest_memo_destroy`.
/// @return OK, ERR_INVALID for an empty directory or a NULL `out`, or
/// ERR_ALLOC when the handle or its cache cannot be created.
mano_status_t mano_digest_memo_create(const char *directory,
                                      size_t directory_size,
                                      mano_digest_memo_t **out);

/// Releases `memo` and every path its session cache copied; NULL is a no-op.
void mano_digest_memo_destroy(mano_digest_memo_t *memo);

/// The digest of the file at `path`. The memo is trusted only while the file
/// keeps the size and modification time it was memoized with, so a file that
/// changed is hashed again; a missing, unreadable or damaged memo is a miss,
/// never an error. A file whose size and time cannot be read is hashed and not
/// memoized, because nothing could later prove it unchanged.
/// @param memo Handle from `create`.
/// @param path Borrowed path bytes the hasher opens; the core hasher takes a
/// NUL-terminated path, so the bytes are copied before hashing.
/// @param path_size Byte count of `path`.
/// @param out Receives the digest on success; untouched otherwise.
/// @return OK, ERR_INVALID for a NULL handle, out parameter or path, ERR_ALLOC
/// when the path copy cannot be made, or ERR_IO when the file cannot be read.
/// A memo that cannot be written is not reported: the cache exists to save
/// work, so losing it must never fail the call that would have used it.
mano_status_t mano_digest_memo_digest(mano_digest_memo_t *memo,
                                      const char *path, size_t path_size,
                                      mano_sha256_digest_t *out);

#endif // MANO_ENGINE_PLATFORM_DIGEST_MEMO_H
