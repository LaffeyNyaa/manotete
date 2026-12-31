#ifndef MANO_GAME_CORE_SETTINGS_H
#define MANO_GAME_CORE_SETTINGS_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/settings_types.h"

/// Admin password a fresh or empty lobby setting starts with.
#define MANO_DEFAULT_ADMIN_PASSWORD "233"

/// Initializes `out` to the empty state.
void mano_settings_init(mano_settings_t *out);

/// Fills `out` with locale-aware defaults, applying the detected language.
/// @return OK, or ERR_ALLOC when a default text cannot be stored.
mano_status_t mano_settings_defaults(mano_settings_t *out);

/// Releases every string and list entry owned by `settings` and zeroes it.
void mano_settings_destroy(mano_settings_t *settings);

/// Replaces `*slot` with a copy of `size` bytes at `text`; NULL or empty text
/// leaves `*slot` empty.
/// @return OK, ERR_INVALID for a NULL text with a non-zero size, or ERR_ALLOC.
mano_status_t mano_settings_set_text(char **slot, const char *text,
                                     size_t size);

/// @return `value` or an empty string when `value` is NULL.
const char *mano_settings_text(const char *value);

/// Replaces the lobby role list with a copy of `roles`.
mano_status_t mano_settings_set_lobby_roles(mano_lobby_role_list_t *list,
                                            const mano_lobby_role_t *roles,
                                            size_t count);

/// Loads settings from the JSON file at `path`; false when the file is missing
/// or unparsable. Unlisted fields keep their current values, while empty online
/// providers and models fall back to their defaults.
bool mano_settings_load(mano_settings_t *target, const char *path);

/// Serializes settings as JSON into the file at `path`; false on failure.
/// The file carries the online provider keys, so it is narrowed to the owner
/// on POSIX once written; Windows keeps its inherited ACL.
bool mano_settings_save(const mano_settings_t *source, const char *path);

#endif // MANO_GAME_CORE_SETTINGS_H
