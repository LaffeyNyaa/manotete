#ifndef MANO_GAME_DATA_RENAME_H
#define MANO_GAME_DATA_RENAME_H

#include <stddef.h>

typedef struct mano_store mano_store_t;

/// Renames a character, cascading the id change into its scripts.
/// @param store Store to edit; must not be NULL.
/// @param index Character position.
/// @param name Borrowed desired name.
/// @param name_size Byte count of `name`.
/// @return Empty string on success, else a borrowed localized error key valid
/// while the store lives.
const char *mano_rename_character(const mano_store_t *store, size_t index,
                                  const char *name, size_t name_size);

/// Renames a map, cascading the id change into its scripts.
/// @param store Store to edit; must not be NULL.
/// @param index Map position.
/// @param name Borrowed desired name.
/// @param name_size Byte count of `name`.
/// @return Empty string on success, else a borrowed localized error key.
const char *mano_rename_map(const mano_store_t *store, size_t index,
                            const char *name, size_t name_size);

/// Renames a script.
/// @param store Store to edit; must not be NULL.
/// @param index Script position.
/// @param name Borrowed desired name.
/// @param name_size Byte count of `name`.
/// @return Empty string on success, else a borrowed localized error key.
const char *mano_rename_script(const mano_store_t *store, size_t index,
                               const char *name, size_t name_size);

#endif // MANO_GAME_DATA_RENAME_H
