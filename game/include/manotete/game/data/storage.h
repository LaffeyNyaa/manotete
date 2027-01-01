#ifndef MANO_GAME_DATA_STORAGE_H
#define MANO_GAME_DATA_STORAGE_H

typedef struct mano_store mano_store_t;

/// Loads the characters, maps and scripts from the store's user directory.
/// @param data Store to populate; must not be NULL.
void mano_storage_io_load_characters(const mano_store_t *data);

/// @param data Store to populate; must not be NULL.
void mano_storage_io_load_maps(const mano_store_t *data);

/// @param data Store to populate; must not be NULL.
void mano_storage_io_load_scripts(const mano_store_t *data);

#endif // MANO_GAME_DATA_STORAGE_H
