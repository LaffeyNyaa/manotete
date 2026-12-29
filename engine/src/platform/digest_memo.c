#include "manotete/engine/platform/digest_memo.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/digest_memo_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"

// Field widths of the record; with the magic they add up to the record size the
// header publishes, so a record is exactly one block and a decoder can reject
// any other length without reading a field.
#define MEMO_REVISION_SIZE 4U
#define MEMO_WIDTH_SIZE 8U
#define MEMO_DIGEST_SIZE 32U

static const char MEMO_MAGIC[] = "MANOTETEDMEM";

// Bumping this makes every record this build reads a parse failure, so a layout
// change recomputes instead of mistrusting half a record.
static const uint32_t MEMO_REVISION = 1U;
static const char MEMO_EXTENSION[] = ".bin";

// One remembered digest of this session, keyed by the path bytes it was
// computed for.
typedef struct memo_session_entry {
    char *path;
    size_t path_size;
    mano_sha256_digest_t digest;
} memo_session_entry;

// The session cache; a linear scan is enough because a session touches only a
// handful of files.
typedef struct memo_session_list {
    memo_session_entry *items;
    size_t count;
    size_t capacity;
} memo_session_list;

struct mano_digest_memo {
    char *directory;
    size_t directory_size;
    memo_session_list session;
};

static mano_text_result_t make_text(mano_status_t status, char *text) {
    mano_text_result_t result = {status, text};
    return result;
}

// @return An owned NUL-terminated copy of the first `size` bytes at `data`, or
// NULL when allocation fails.
static char *copy_text(const char *data, size_t size) {
    char *text = malloc(size + 1U);

    if (text == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(text, data, size);
    }

    text[size] = '\0';
    return text;
}

static mano_status_t hash_at(const char *path, size_t path_size,
                             mano_sha256_digest_t *out) {
    // The hasher takes a NUL-terminated path, so the borrowed bytes are copied
    // once per computed digest; a memo hit never reaches this point.
    char *text = copy_text(path, path_size);

    if (text == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status = mano_sha256_hash_file(text, out);

    free(text);
    return status;
}

// @return The owned path of the memo for `path`, or NULL when it cannot be
// built; the caller releases it with `free`.
static char *memo_path_of(const mano_digest_memo_t *memo, const char *path,
                          size_t path_size, size_t *out_size) {
    const mano_text_result_t name = mano_digest_memo_file_name(path, path_size);

    if (name.status != MANO_OK) {
        return NULL;
    }

    const size_t name_size = strlen(name.text);

    const mano_text_result_t joined = mano_file_join(
        memo->directory, memo->directory_size, name.text, name_size);

    free(name.text);

    if (joined.status != MANO_OK) {
        return NULL;
    }

    *out_size = strlen(joined.text);
    return joined.text;
}

// @return True when a readable, well-formed record sits at `memo_path`; a
// missing, unreadable or damaged file is a miss, never an error.
static bool memo_read(const char *memo_path, size_t memo_path_size,
                      mano_digest_memo_entry_t *out) {
    const mano_bytes_result_t bytes =
        mano_file_io_read(memo_path, memo_path_size);

    if (bytes.status != MANO_OK) {
        return false;
    }

    const bool found =
        mano_digest_memo_decode(bytes.data, bytes.size, out) == MANO_OK;

    free(bytes.data);
    return found;
}

// @return True when the memo on disk still describes the file `stamp` was read
// from, so the caller can skip hashing it.
static bool memo_hit(const mano_digest_memo_t *memo, const char *path,
                     size_t path_size, const mano_digest_memo_entry_t *stamp,
                     mano_sha256_digest_t *out) {
    size_t memo_path_size = 0U;
    char *memo_path = memo_path_of(memo, path, path_size, &memo_path_size);

    if (memo_path == NULL) {
        return false;
    }

    mano_digest_memo_entry_t remembered = {0};

    bool hit = memo_read(memo_path, memo_path_size, &remembered);

    if (hit && (remembered.size != stamp->size ||
                remembered.modified != stamp->modified)) {
        hit = false;
    }

    if (hit) {
        *out = remembered.digest;
    }

    free(memo_path);
    return hit;
}

// Records `stamp` on disk for the next session. The status is dropped on
// purpose: the memo is a cache, so a full or read-only disk must never fail the
// call that already produced its digest.
static void memo_write(const mano_digest_memo_t *memo, const char *path,
                       size_t path_size,
                       const mano_digest_memo_entry_t *stamp) {
    size_t memo_path_size = 0U;
    char *memo_path = memo_path_of(memo, path, path_size, &memo_path_size);

    if (memo_path == NULL) {
        return;
    }

    uint8_t record[MANO_DIGEST_MEMO_RECORD_SIZE] = {0};
    size_t written = 0U;

    if (mano_digest_memo_encode(stamp, record, sizeof(record), &written) ==
        MANO_OK) {
        (void)mano_file_io_write(memo_path, memo_path_size, record, written);
    }

    free(memo_path);
}

// @return True and a stamp holding the file's current size and time, or false
// when either reading fails, in which case no later session could prove the
// file unchanged either.
static bool stamp_of(const char *path, size_t path_size,
                     mano_digest_memo_entry_t *out) {
    uint64_t size = 0U;
    int64_t modified = 0;

    if (mano_file_io_size(path, path_size, &size) != MANO_OK ||
        mano_file_io_modified(path, path_size, &modified) != MANO_OK) {
        return false;
    }

    out->size = size;
    out->modified = modified;
    return true;
}

static bool session_lookup(const mano_digest_memo_t *memo, const char *path,
                           size_t path_size, mano_sha256_digest_t *out) {
    for (size_t index = 0U; index < memo->session.count; ++index) {
        const memo_session_entry *entry = &memo->session.items[index];

        if (entry->path_size == path_size &&
            (path_size == 0U || memcmp(entry->path, path, path_size) == 0)) {
            *out = entry->digest;
            return true;
        }
    }

    return false;
}

// A cache that cannot grow only costs work later, so a failure here never
// blocks the caller that already holds its digest.
static void session_store(mano_digest_memo_t *memo, const char *path,
                          size_t path_size, mano_sha256_digest_t digest) {
    memo_session_list *session = &memo->session;

    if (session->count == session->capacity) {
        const size_t capacity =
            session->capacity == 0U ? 16U : session->capacity * 2U;

        if (capacity < session->capacity) {
            return;
        }

        memo_session_entry *grown =
            realloc(session->items, capacity * sizeof(memo_session_entry));

        if (grown == NULL) {
            return;
        }

        session->items = grown;
        session->capacity = capacity;
    }

    char *path_copy = copy_text(path, path_size);

    if (path_copy == NULL) {
        return;
    }

    session->items[session->count++] =
        (memo_session_entry){path_copy, path_size, digest};
}

mano_text_result_t mano_digest_memo_file_name(const char *path,
                                              size_t path_size) {
    if (path == NULL && path_size != 0U) {
        return make_text(MANO_ERR_INVALID, NULL);
    }

    char hex[65] = {0};

    const mano_sha256_digest_t digest =
        mano_sha256_hash(path == NULL ? "" : path, path_size);

    mano_sha256_hex(digest, hex);

    char *name = malloc(64U + sizeof(MEMO_EXTENSION) + 1U);

    if (name == NULL) {
        return make_text(MANO_ERR_ALLOC, NULL);
    }

    memcpy(name, hex, 64U);
    memcpy(name + 64U, MEMO_EXTENSION, sizeof(MEMO_EXTENSION));
    return make_text(MANO_OK, name);
}

mano_status_t mano_digest_memo_encode(const mano_digest_memo_entry_t *entry,
                                      uint8_t *out, size_t out_size,
                                      size_t *written) {
    if (entry == NULL || out == NULL || written == NULL) {
        return MANO_ERR_INVALID;
    }

    if (out_size != MANO_DIGEST_MEMO_RECORD_SIZE) {
        return MANO_ERR_RANGE;
    }

    uint8_t *cursor = out;

    memcpy(cursor, MEMO_MAGIC, sizeof(MEMO_MAGIC) - 1U);
    cursor += sizeof(MEMO_MAGIC) - 1U;

    mano_bytes_put_u32_le(cursor, MEMO_REVISION);
    cursor += MEMO_REVISION_SIZE;

    mano_bytes_put_u64_le(cursor, entry->size);
    cursor += MEMO_WIDTH_SIZE;

    mano_bytes_put_u64_le(cursor, (uint64_t)entry->modified);
    cursor += MEMO_WIDTH_SIZE;

    memcpy(cursor, entry->digest.bytes, MEMO_DIGEST_SIZE);

    *written = MANO_DIGEST_MEMO_RECORD_SIZE;
    return MANO_OK;
}

mano_status_t mano_digest_memo_decode(const uint8_t *data, size_t size,
                                      mano_digest_memo_entry_t *out) {
    if (data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (size != MANO_DIGEST_MEMO_RECORD_SIZE ||
        memcmp(data, MEMO_MAGIC, sizeof(MEMO_MAGIC) - 1U) != 0) {
        return MANO_ERR_PARSE;
    }

    const uint8_t *cursor = data + (sizeof(MEMO_MAGIC) - 1U);

    if (mano_bytes_get_u32_le(cursor) != MEMO_REVISION) {
        return MANO_ERR_PARSE;
    }

    cursor += MEMO_REVISION_SIZE;

    mano_digest_memo_entry_t entry = {0};

    entry.size = mano_bytes_get_u64_le(cursor);
    cursor += MEMO_WIDTH_SIZE;

    // The width field holds the two's complement bits, so a negative time
    // survives the unsigned round trip on every platform this build supports.
    entry.modified = (int64_t)mano_bytes_get_u64_le(cursor);
    cursor += MEMO_WIDTH_SIZE;

    memcpy(entry.digest.bytes, cursor, MEMO_DIGEST_SIZE);

    *out = entry;
    return MANO_OK;
}

mano_status_t mano_digest_memo_create(const char *directory,
                                      size_t directory_size,
                                      mano_digest_memo_t **out) {
    if (directory == NULL || directory_size == 0U || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_digest_memo_t *memo = calloc(1U, sizeof(*memo));

    if (memo == NULL) {
        return MANO_ERR_ALLOC;
    }

    memo->directory = copy_text(directory, directory_size);

    if (memo->directory == NULL) {
        free(memo);
        return MANO_ERR_ALLOC;
    }

    memo->directory_size = directory_size;

    // A directory that cannot be created only disables the disk layer, so the
    // handle still opens and every digest is computed in memory instead.
    (void)mano_file_io_make_dir(directory, directory_size);

    *out = memo;
    return MANO_OK;
}

void mano_digest_memo_destroy(mano_digest_memo_t *memo) {
    if (memo == NULL) {
        return;
    }

    for (size_t index = 0U; index < memo->session.count; ++index) {
        free(memo->session.items[index].path);
    }

    free(memo->session.items);
    free(memo->directory);
    free(memo);
}

mano_status_t mano_digest_memo_digest(mano_digest_memo_t *memo,
                                      const char *path, size_t path_size,
                                      mano_sha256_digest_t *out) {
    if (memo == NULL || out == NULL || path == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_sha256_digest_t remembered = {{0}};

    if (session_lookup(memo, path, path_size, &remembered)) {
        *out = remembered;
        return MANO_OK;
    }

    mano_digest_memo_entry_t stamp = {0};
    const bool stamped = stamp_of(path, path_size, &stamp);

    if (stamped && memo_hit(memo, path, path_size, &stamp, &remembered)) {
        *out = remembered;
        session_store(memo, path, path_size, remembered);
        return MANO_OK;
    }

    mano_sha256_digest_t computed = {{0}};
    const mano_status_t status = hash_at(path, path_size, &computed);

    if (status != MANO_OK) {
        return status;
    }

    if (stamped) {
        stamp.digest = computed;
        memo_write(memo, path, path_size, &stamp);
    }

    session_store(memo, path, path_size, computed);
    *out = computed;
    return MANO_OK;
}
