#ifndef MANO_ENGINE_PLATFORM_ARCHIVE_H
#define MANO_ENGINE_PLATFORM_ARCHIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/archive_types.h"

/// A list of archive entries that grows as entries are appended. The handle is
/// opaque; each entry's name and data buffers are owned by the list.
typedef struct mano_archive_entry_list mano_archive_entry_list_t;

/// Creates an empty entry list.
/// @return The new handle, or NULL when it cannot be allocated.
mano_archive_entry_list_t *mano_archive_entry_list_create(void);

/// Releases `list` and every entry it holds; NULL is a no-op.
void mano_archive_entry_list_destroy(mano_archive_entry_list_t *list);

/// @return The number of entries held, or zero for NULL.
size_t mano_archive_entry_list_count(const mano_archive_entry_list_t *list);

/// @return A borrowed pointer to entry `index`, or NULL when `index` is out of
/// range. The list keeps ownership and the pointer stays valid until the list
/// is destroyed or appended to.
const mano_archive_entry_t *
mano_archive_entry_list_at(const mano_archive_entry_list_t *list, size_t index);

/// Appends one entry, copying `name` and `data` into buffers the list owns.
/// @param name Entry name bytes; must not hold a NUL.
/// @param name_size Byte count of `name`.
/// @param data Borrowed payload; may be NULL when `data_size` is zero.
/// @param data_size Byte count of `data`.
/// @param index Receives the appended entry's position; may be NULL.
/// @return OK, ERR_INVALID for a NULL list or for a name that is NULL or
/// empty, over 65535 bytes or holding a NUL, ERR_RANGE when the name or data
/// is NULL with a non-zero size or the list is full, or ERR_ALLOC.
mano_status_t mano_archive_entry_list_append(mano_archive_entry_list_t *list,
                                             const char *name, size_t name_size,
                                             const uint8_t *data,
                                             size_t data_size, size_t *index);

/// Reads and validates all entries of a ZIP file into a fresh list: every name
/// must be NUL-free valid UTF-8 whose local header matches the central
/// directory, and the whole archive must stay inside the format bounds.
/// @param path The archive file path, UTF-8 on every platform.
/// @param out_list Receives an owned list, untouched on failure.
/// @return OK, ERR_INVALID for a NULL argument, ERR_IO when the file cannot be
/// opened or read, ERR_NOT_FOUND when it is absent, ERR_UNSUPPORTED for
/// encryption, ZIP64 records or an unsupported method, ERR_RANGE when the
/// archive exceeds the format bounds, ERR_ALLOC, or ERR_PARSE when the
/// structure is malformed.
mano_status_t mano_archive_read(const char *path, size_t path_size,
                                mano_archive_entry_list_t **out_list);

/// Writes every entry of `list` into one ZIP file at `path`. The file is
/// staged next to the target and renamed over it, so an interrupted write
/// keeps the previous archive intact.
/// @return OK, ERR_INVALID for a NULL argument or an entry whose name is
/// empty, over 65535 bytes or holds a NUL, ERR_UNSUPPORTED when there are more
/// entries than a plain directory can express or an entry reaches 4 GiB,
/// ERR_RANGE when the finished archive would reach 4 GiB, ERR_ALLOC, or
/// ERR_IO when a file cannot be written or replaced.
mano_status_t mano_archive_write(const char *path, size_t path_size,
                                 const mano_archive_entry_list_t *list);

/// @return True for a non-empty relative path free of traversal (`..`), drive
/// syntax (`:`), Windows-reserved device names and any other segment Windows
/// would silently rewrite, splitting on both `/` and `\`.
bool mano_archive_safe_relative(const char *value, size_t value_size);

#endif // MANO_ENGINE_PLATFORM_ARCHIVE_H
