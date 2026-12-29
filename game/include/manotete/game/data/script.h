#ifndef MANO_GAME_DATA_SCRIPT_H
#define MANO_GAME_DATA_SCRIPT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/script_types.h"

typedef struct mano_store mano_store_t;

/// Builds an empty script document.
/// @param out Receives the document, replacing its contents.
/// @return OK, or ERR_INVALID for a NULL `out`.
mano_status_t mano_script_document_init(mano_script_document_t *out);

/// Releases every string and list `script` owns and clears it to the empty
/// state.
/// @param script Script document to clear; NULL is a no-op.
void mano_script_document_destroy(mano_script_document_t *script);

/// Deep-copies `source`.
/// @param source Document to copy; must not be NULL.
/// @param out Receives the copy, replacing its contents.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC, which leaves
/// `out` empty.
mano_status_t mano_script_document_clone(const mano_script_document_t *source,
                                         mano_script_document_t *out);

/// Releases the captured characters and bound map of `snapshot`.
/// @param snapshot Snapshot to clear; NULL is a no-op.
void mano_script_snapshot_clear(mano_script_snapshot_t *snapshot);

/// @param entry Script scene entry to inspect; may be NULL.
/// @return True when the entry is bound to a map scene and carries its echo
/// snapshot.
bool mano_script_scene_echo(const mano_script_scene_entry_t *entry);

/// @param bound_map Map to inspect; may be NULL.
/// @param has_map_scene Whether `map_scene` holds a scene index.
/// @param map_scene Bound scene index.
/// @return The indoor echo of the bound map scene, false when unbound or out of
/// range.
bool mano_map_scene_echo(const mano_map_t *bound_map, bool has_map_scene,
                         int map_scene);

/// Appends a scene bound to a map scene index; `has_map_scene` false leaves the
/// entry unbound.
/// @param script Document to extend; must not be NULL.
/// @param name Borrowed scene name.
/// @param name_size Byte count of `name`.
/// @param has_map_scene Whether `map_scene` is set.
/// @param map_scene Bound map scene index.
/// @return The new entry's index, or -1 on NULL or allocation failure.
int mano_script_document_scene_add(mano_script_document_t *script,
                                   const char *name, size_t name_size,
                                   bool has_map_scene, int map_scene);

/// Removes the scene at `index`; out-of-range indices are ignored.
/// @param script Document to shrink; may be NULL.
/// @param index Scene position to drop.
void mano_script_document_scene_remove(mano_script_document_t *script,
                                       size_t index);

/// Moves the scene at `from` to `to`; out-of-range or equal indices are
/// ignored.
/// @param script Document to reorder; may be NULL.
/// @param from Scene position to move.
/// @param to Scene position it lands on.
void mano_script_document_scene_move(mano_script_document_t *script,
                                     size_t from, size_t to);

/// Adds a line to a scene.
/// @param script Document to extend; must not be NULL.
/// @param scene_index Scene to extend.
/// @param text Borrowed line text.
/// @param text_size Byte count of `text`.
/// @return The new line's index, or -1 for an invalid scene or allocation
/// failure.
int mano_script_document_line_add(mano_script_document_t *script,
                                  size_t scene_index, const char *text,
                                  size_t text_size);

/// Removes the line at `line_index` of `scene_index`; out-of-range values are
/// ignored.
/// @param script Document to shrink; may be NULL.
/// @param scene_index Scene holding the line.
/// @param line_index Line position to drop.
void mano_script_document_line_remove(mano_script_document_t *script,
                                      size_t scene_index, size_t line_index);

/// Moves one line within `scene_index`; out-of-range or equal indices are
/// ignored.
/// @param script Document to reorder; may be NULL.
/// @param scene_index Scene holding the line.
/// @param from Line position to move.
/// @param to Line position it lands on.
void mano_script_document_line_move(mano_script_document_t *script,
                                    size_t scene_index, size_t from, size_t to);

/// Whether a non-empty name is unique after trimming and ASCII case folding.
/// @param data Store holding the scripts; must not be NULL.
/// @param name Borrowed name to test.
/// @param name_size Byte count of `name`.
/// @param skip True when `skip_index` excludes a script being renamed.
/// @param skip_index Excluded script position, used only when `skip` is true.
/// @return True when the name is usable and free.
bool mano_script_name_available(const mano_store_t *data, const char *name,
                                size_t name_size, bool skip, size_t skip_index);

/// Stable voice file name for one line of one scene.
/// @param scene_index Scene position.
/// @param line_index Line position.
/// @return OK and the owned file name, which the caller frees; ERR_ALLOC.
mano_text_result_t mano_script_voice_name(size_t scene_index,
                                          size_t line_index);

/// Default name for the scene about to be added, numbered from the script's
/// current scene count.
/// @param script Document to inspect; must not be NULL.
/// @return OK and the owned name, which the caller frees; ERR_ALLOC.
mano_text_result_t mano_script_scene_name(const mano_script_document_t *script);

/// Collects every asset path a script refers to, relative to the user dir.
/// @param script Document to inspect; must not be NULL.
/// @param data Store holding the library; must not be NULL.
/// @param out Receives the distinct paths, replacing its contents; release with
/// `mano_asset_list_destroy`.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC.
mano_status_t mano_script_assets(const mano_script_document_t *script,
                                 const mano_store_t *data,
                                 mano_asset_list_t *out);

/// Releases the owned paths of `list`.
/// @param list List to clear; NULL is a no-op.
void mano_asset_list_destroy(mano_asset_list_t *list);

#endif // MANO_GAME_DATA_SCRIPT_H
