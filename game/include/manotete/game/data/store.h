#ifndef MANO_GAME_DATA_STORE_H
#define MANO_GAME_DATA_STORE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/migration.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store_types.h"

/// Owns the characters, maps and scripts stored under the user directory.
typedef struct mano_store mano_store_t;

/// Loads the whole library from `user_dir` and brings it onto the
/// id-is-display-name layout.
/// @param user_dir Borrowed user directory path.
/// @param user_dir_size Byte count of `user_dir`.
/// @param out Receives the store only on success; the caller releases it with
/// `mano_store_destroy`.
/// @return OK, ERR_INVALID, ERR_ALLOC, or ERR_IO.
mano_status_t mano_store_create(const char *user_dir, size_t user_dir_size,
                                mano_store_t **out);

/// Releases `store` and everything it owns; NULL is a no-op.
/// @param store Store to release.
void mano_store_destroy(mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @return The borrowed NUL-terminated user directory path, or NULL.
const char *mano_store_user_dir(const mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @return The mutable character list, or NULL.
mano_character_list_t *mano_store_characters_mut(mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @return The borrowed character list, or NULL.
const mano_character_list_t *mano_store_characters(const mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @param index Character position.
/// @return The character at `index`, or NULL when out of range.
mano_character_t *mano_store_character_at(mano_store_t *store, size_t index);

/// @param store Store to read; must not be NULL.
/// @param index Character position.
/// @return The character at `index`, or NULL when out of range.
const mano_character_t *mano_store_character_const_at(const mano_store_t *store,
                                                      size_t index);

/// Replaces the store's characters with a deep copy of `source`.
/// @param store Store to update; must not be NULL.
/// @param source Replacement list; must not be NULL.
/// @return OK, ERR_INVALID, or ERR_ALLOC, which leaves the store untouched.
mano_status_t
mano_store_characters_replace(mano_store_t *store,
                              const mano_character_list_t *source);

/// @param store Store to read; must not be NULL.
/// @return The mutable map list, or NULL.
mano_map_list_t *mano_store_maps_mut(mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @return The borrowed map list, or NULL.
const mano_map_list_t *mano_store_maps(const mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @param index Map position.
/// @return The map at `index`, or NULL when out of range.
mano_map_t *mano_store_map_at(mano_store_t *store, size_t index);

/// @param store Store to read; must not be NULL.
/// @param index Map position.
/// @return The map at `index`, or NULL when out of range.
const mano_map_t *mano_store_map_const_at(const mano_store_t *store,
                                          size_t index);

/// Replaces the store's maps with a deep copy of `source`.
/// @param store Store to update; must not be NULL.
/// @param source Replacement list; must not be NULL.
/// @return OK, ERR_INVALID, or ERR_ALLOC, which leaves the store untouched.
mano_status_t mano_store_maps_replace(mano_store_t *store,
                                      const mano_map_list_t *source);

/// @param store Store to read; must not be NULL.
/// @return The mutable script list, or NULL.
mano_script_list_t *mano_store_scripts_mut(mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @return The borrowed script list, or NULL.
const mano_script_list_t *mano_store_scripts(const mano_store_t *store);

/// @param store Store to read; must not be NULL.
/// @param index Script position.
/// @return The script at `index`, or NULL when out of range.
mano_script_document_t *mano_store_script_at(mano_store_t *store, size_t index);

/// @param store Store to read; must not be NULL.
/// @param index Script position.
/// @return The script at `index`, or NULL when out of range.
const mano_script_document_t *
mano_store_script_const_at(const mano_store_t *store, size_t index);

/// Replaces the store's scripts with a deep copy of `source`.
/// @param store Store to update; must not be NULL.
/// @param source Replacement list; must not be NULL.
/// @return OK, ERR_INVALID, or ERR_ALLOC, which leaves the store untouched.
mano_status_t mano_store_scripts_replace(mano_store_t *store,
                                         const mano_script_list_t *source);

/// Creates a character with a free numbered name, its folder and its document.
/// @param store Store to extend; must not be NULL.
/// @param out Receives the new character's index.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_store_character_create(mano_store_t *store, size_t *out);

/// Writes the character next to its assets.
/// @param store Store owning the character; must not be NULL.
/// @param character Character to save; must not be NULL.
/// @return True when the document landed.
bool mano_store_character_save(const mano_store_t *store,
                               const mano_character_t *character);

/// Deletes the character and its folder; false keeps the character in the list.
/// @param store Store to edit; must not be NULL.
/// @param index Character position.
/// @return True when the character was removed.
bool mano_store_character_delete(mano_store_t *store, size_t index);

/// Creates a map with a free numbered name, its folder and its document.
/// @param store Store to extend; must not be NULL.
/// @param out Receives the new map's index.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_store_map_create(mano_store_t *store, size_t *out);

/// Writes the map next to its assets.
/// @param store Store owning the map; must not be NULL.
/// @param map_data Map to save; must not be NULL.
/// @return True when the document landed.
bool mano_store_map_save(const mano_store_t *store, const mano_map_t *map_data);

/// Deletes the map and its folder, unbinding every script that used it.
/// @param store Store to edit; must not be NULL.
/// @param index Map position.
/// @return True when the map was removed.
bool mano_store_map_delete(mano_store_t *store, size_t index);

/// Removes a map scene and follows through to the scripts bound to that map.
/// @param store Store to edit; must not be NULL.
/// @param ref Map and scene indices.
/// @return True when the scene was removed and every document saved.
bool mano_store_map_scene_remove(mano_store_t *store, mano_map_scene_ref_t ref);

/// Snapshots a map scene's indoor echo into every script scene entry bound to
/// it.
/// @param store Store to edit; must not be NULL.
/// @param ref Map and scene indices.
/// @param indoor_echo New echo flag of the scene.
/// @return True when every affected script was saved.
bool mano_store_map_scene_echo_changed(mano_store_t *store,
                                       mano_map_scene_ref_t ref,
                                       bool indoor_echo);

/// Whether another character already carries this name.
/// @param store Store to inspect; must not be NULL.
/// @param name Borrowed name to test.
/// @param name_size Byte count of `name`.
/// @param except_id Borrowed id excluded from the test; empty excludes none.
/// @param except_id_size Byte count of `except_id`.
/// @return True when a different character holds the folded name.
bool mano_store_character_name_taken(const mano_store_t *store,
                                     const char *name, size_t name_size,
                                     const char *except_id,
                                     size_t except_id_size);

/// Whether another map already carries this name.
/// @param store Store to inspect; must not be NULL.
/// @param name Borrowed name to test.
/// @param name_size Byte count of `name`.
/// @param except_id Borrowed id excluded from the test; empty excludes none.
/// @param except_id_size Byte count of `except_id`.
/// @return True when a different map holds the folded name.
bool mano_store_map_name_taken(const mano_store_t *store, const char *name,
                               size_t name_size, const char *except_id,
                               size_t except_id_size);

/// Reloads one character from disk, keeping its position when present.
/// @param store Store to edit; must not be NULL.
/// @param id Borrowed folder id.
/// @param id_size Byte count of `id`.
/// @param out Receives the character's index on success.
/// @return OK, or ERR_NOT_FOUND when the document is missing.
mano_status_t mano_store_character_reload(mano_store_t *store, const char *id,
                                          size_t id_size, size_t *out);

/// Reloads one map from disk, keeping its position when present.
/// @param store Store to edit; must not be NULL.
/// @param id Borrowed folder id.
/// @param id_size Byte count of `id`.
/// @param out Receives the map's index on success.
/// @return OK, or ERR_NOT_FOUND when the document is missing.
mano_status_t mano_store_map_reload(mano_store_t *store, const char *id,
                                    size_t id_size, size_t *out);

/// Creates a script whose id and folder use `name`, already validated and
/// unique.
/// @param store Store to extend; must not be NULL.
/// @param name Borrowed script name.
/// @param name_size Byte count of `name`.
/// @param out Receives the new script's index.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_store_script_create(mano_store_t *store, const char *name,
                                       size_t name_size, size_t *out);

/// Writes the script next to its voices and merges local state into its
/// snapshot.
/// @param store Store owning the script; must not be NULL.
/// @param index Script position; `mano_store_script_at` stays valid if this
/// returns true.
/// @return True when the document landed.
bool mano_store_script_save(mano_store_t *store, size_t index);

/// Writes a script document without touching its snapshot, for restores and
/// load-time repair.
/// @param store Store owning the script; must not be NULL.
/// @param script Script document to save; must not be NULL.
/// @return True when the document landed.
bool mano_store_script_save_document(const mano_store_t *store,
                                     const mano_script_document_t *script);

/// Deletes the script and its folder; false keeps the script in the list.
/// @param store Store to edit; must not be NULL.
/// @param index Script position.
/// @return True when the script was removed.
bool mano_store_script_delete(mano_store_t *store, size_t index);

/// @param store Store to read; must not be NULL.
/// @return The character folder renames a startup migration applied.
const mano_startup_renames_t *
mano_store_load_renames(const mano_store_t *store);

/// Resolves a relative asset path under the user directory.
/// @param store Store to read; must not be NULL.
/// @param relative Borrowed relative path.
/// @param relative_size Byte count of `relative`.
/// @return OK and the owned joined path, empty when `relative` is not safe;
/// ERR_INVALID or ERR_ALLOC.
mano_text_result_t mano_store_path(const mano_store_t *store,
                                   const char *relative, size_t relative_size);

/// @param store Store to read; must not be NULL.
/// @param character Character whose folder is resolved.
/// @return OK and the owned folder path, which the caller frees; ERR_ALLOC.
mano_text_result_t mano_store_character_dir(const mano_store_t *store,
                                            const mano_character_t *character);

/// @param store Store to read; must not be NULL.
/// @param map_data Map whose folder is resolved.
/// @return OK and the owned folder path, which the caller frees; ERR_ALLOC.
mano_text_result_t mano_store_map_dir(const mano_store_t *store,
                                      const mano_map_t *map_data);

/// @param store Store to read; must not be NULL.
/// @param script Script whose folder is resolved.
/// @return OK and the owned folder path, which the caller frees; ERR_ALLOC.
mano_text_result_t mano_store_script_dir(const mano_store_t *store,
                                         const mano_script_document_t *script);

/// Deletes an expression and its sprite file when no longer referenced.
/// @param store Store owning the character's folder; must not be NULL.
/// @param target Character whose expression is deleted; must not be NULL.
/// @param index Expression position.
/// @return True when the expression was removed.
bool mano_store_expression_delete(mano_store_t *store,
                                  const mano_character_t *target, size_t index);

/// Releases every entry of a character list and clears it.
/// @param items List to clear; NULL is a no-op.
void mano_store_clear_characters(mano_character_list_t *items);

/// Releases every entry of a map list and clears it.
/// @param items List to clear; NULL is a no-op.
void mano_store_clear_maps(mano_map_list_t *items);

/// Releases every entry of a script list and clears it.
/// @param items List to clear; NULL is a no-op.
void mano_store_clear_scripts(mano_script_list_t *items);

/// Empties the `.trash` folder beside one library category.
/// @param category_dir Borrowed category directory.
/// @param category_dir_size Byte count of `category_dir`.
void mano_store_sweep_trash(const char *category_dir, size_t category_dir_size);

/// Moves one library folder through `.trash` and removes its contents quietly,
/// so a folder still held by another process never blocks the library edit.
/// @param store Store owning the folder; must not be NULL.
/// @param relative Borrowed user-dir-relative folder path.
/// @param relative_size Byte count of `relative`.
/// @return True when the folder was removed or already absent.
bool mano_store_discard_folder(const mano_store_t *store, const char *relative,
                               size_t relative_size);

#endif // MANO_GAME_DATA_STORE_H
