#ifndef MANO_ENGINE_PLATFORM_DIGEST_MEMO_TYPES_H
#define MANO_ENGINE_PLATFORM_DIGEST_MEMO_TYPES_H

#include <stdint.h>

#include "manotete/engine/core/sha256_digest_types.h"

/// One remembered file digest together with the two readings a memo is trusted
/// by: the digest stays valid only while the file keeps this size and
/// modification time, so a file that changed is hashed again instead of read
/// from the memo.
typedef struct mano_digest_memo_entry {
    uint64_t size;
    int64_t modified;
    mano_sha256_digest_t digest;
} mano_digest_memo_entry_t;

#endif // MANO_ENGINE_PLATFORM_DIGEST_MEMO_TYPES_H
