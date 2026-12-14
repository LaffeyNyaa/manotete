#ifndef MANOTETE_GAME_DATA_ENTITY_PATHS_H
#define MANOTETE_GAME_DATA_ENTITY_PATHS_H

#include <string>
#include <utility>
#include <vector>

#include "manotete/game/data/model.h"

namespace manotete::game::data {
using id_pair = std::pair<std::string, std::string>;

/** Repoints a character's stored asset paths from the pair's old folder id to
    its new one. */
void rewrite_character_paths(character &target, const id_pair &rename);

/** Repoints a map's stored asset paths from the pair's old folder id to its new
    one. */
void rewrite_map_paths(map &target, const id_pair &rename);

/** Repoints a script's voice paths from the pair's old folder id to its new
 * one.
 */
void rewrite_script_voice_paths(script_document &target, const id_pair &rename);

/** Rewrites every character and map reference in a script; true when anything
    changed. */
bool rewrite_script_references(script_document &target,
                               const std::vector<id_pair> &characters,
                               const std::vector<id_pair> &maps);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_ENTITY_PATHS_H
