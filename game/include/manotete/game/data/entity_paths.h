#ifndef MANO_GAME_DATA_ENTITY_PATHS_H
#define MANO_GAME_DATA_ENTITY_PATHS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store_types.h"

/// Repoints stored entity and script paths after a folder move. Every rewrite
/// is bounded by the same prefix rule as `mano_rewrite_path_prefix`.

/// Repoints a character's stored asset paths from the pair's old folder id to
/// its new one.
/// @param target Character to update; must not be NULL.
/// @param rename Owned old and new ids.
void mano_entity_paths_rewrite_character_paths(mano_character_t *target,
                                               const mano_id_pair_t *rename);

/// The prefix form of the character repoint, so a copied document can move its
/// files between any two folders, not only a rename of its own.
/// @param target Character to update; must not be NULL.
/// @param prefixes Old and new folder prefix.
void mano_entity_paths_rewrite_character_paths_prefix(
    const mano_character_t *target, mano_path_prefix_pair_t prefixes);

/// Repoints a map's stored asset paths from the pair's old folder id to its new
/// one.
/// @param target Map to update; must not be NULL.
/// @param rename Owned old and new ids.
void mano_entity_paths_rewrite_map_paths(mano_map_t *target,
                                         const mano_id_pair_t *rename);

/// The prefix form of the map repoint, matching the character one.
/// @param target Map to update; must not be NULL.
/// @param prefixes Old and new folder prefix.
void mano_entity_paths_rewrite_map_paths_prefix(
    const mano_map_t *target, mano_path_prefix_pair_t prefixes);

/// Repoints a script's voice paths and snapshot paths from the pair's old
/// folder id to its new one.
/// @param target Script to update; must not be NULL.
/// @param rename Owned old and new ids.
void mano_entity_paths_rewrite_script_voice_paths(
    const mano_script_document_t *target, const mano_id_pair_t *rename);

/// Rewrites every character and map reference in a script.
/// @param target Script to update; must not be NULL.
/// @param characters Character id renames to follow; may be NULL.
/// @param maps Map id renames to follow; may be NULL.
/// @return True when anything changed.
bool mano_entity_paths_rewrite_script_references(
    const mano_script_document_t *target, const mano_id_pair_list_t *characters,
    const mano_id_pair_list_t *maps);

#endif // MANO_GAME_DATA_ENTITY_PATHS_H
