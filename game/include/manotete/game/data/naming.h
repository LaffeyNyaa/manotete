#ifndef MANO_GAME_DATA_NAMING_H
#define MANO_GAME_DATA_NAMING_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/model_types.h"

/// Whether `name` can serve unchanged as a folder and file name on every
/// supported platform: non-empty, within `MANO_NAME_CAPACITY`
/// UTF-8 bytes, no characters or trailing dots a filesystem rejects, and no
/// reserved device name.
/// @param name Borrowed name to inspect.
/// @param size Byte count of `name`.
/// @return True when the name is usable as it stands.
bool mano_name_usable(const char *name, size_t size);

/// Whether `id` names exactly one folder inside the library rather than a path:
/// a safe relative path that carries no separator, so joining it under a
/// library prefix can never resolve outside that prefix. Every id read back
/// from a package or a stored document is checked with this before it is
/// joined into a path.
/// @param id Borrowed id to inspect.
/// @param size Byte count of `id`.
/// @return True when the id stays one folder inside the library.
bool mano_id_usable(const char *id, size_t size);

/// Repairs one stored name for use as a folder name: trims it, replaces every
/// rejected character with `_`, drops trailing dots and spaces, and truncates
/// it on a UTF-8 boundary. An empty result becomes `fallback`.
/// @param raw Borrowed stored name.
/// @param raw_size Byte count of `raw`.
/// @param fallback Borrowed name used when nothing usable remains.
/// @param fallback_size Byte count of `fallback`.
/// @return OK and the repaired name, which the caller frees; ERR_INVALID for a
/// NULL text with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_name_repair(const char *raw, size_t raw_size,
                                    const char *fallback, size_t fallback_size);

/// Truncates `base` on a UTF-8 boundary so `extra` more bytes still fit within
/// the name capacity.
/// @param base Borrowed name to shorten.
/// @param base_size Byte count of `base`.
/// @param extra Bytes a caller appends after the result.
/// @return OK and the shortened name, which the caller frees; ERR_INVALID for
/// a NULL `base` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_name_fit(const char *base, size_t base_size,
                                 size_t extra);

/// Rewrites `value` from the pair's old prefix to its new one; values outside
/// the prefix are copied unchanged.
/// @param value Borrowed stored path.
/// @param value_size Byte count of `value`.
/// @param prefixes Old and new prefix to swap.
/// @return OK and the rewritten path, which the caller frees (NULL when
/// `value` is empty); ERR_INVALID for a NULL text with a non-zero size, or
/// ERR_ALLOC.
mano_text_result_t mano_rewrite_path_prefix(const char *value,
                                            size_t value_size,
                                            mano_path_prefix_pair_t prefixes);

/// Renames a storage folder through a temporary name, so changing only the
/// letter case still works on case-insensitive filesystems.
/// @param from Borrowed folder path the move starts from.
/// @param from_size Byte count of `from`.
/// @param to Borrowed folder path the move lands on.
/// @param to_size Byte count of `to`.
/// @return True on success; false leaves the original folder in place.
bool mano_rename_directory(const char *from, size_t from_size, const char *to,
                           size_t to_size);

#endif // MANO_GAME_DATA_NAMING_H
