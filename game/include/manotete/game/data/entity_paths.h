#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/game/data/model.h"

namespace manotete::game::data {

using id_pair = std::pair<std::string, std::string>;

/** Repoints a character's stored asset paths from its old folder id to its new
    one. */
void rewrite_character_paths(character &target, std::string_view old_id,
                             std::string_view new_id);

/** Repoints a map's stored asset paths from its old folder id to its new one.
 */
void rewrite_map_paths(map &target, std::string_view old_id,
                       std::string_view new_id);

/** Repoints a script's voice paths from its old folder id to its new one. */
void rewrite_script_voice_paths(script_document &target,
                                std::string_view old_id,
                                std::string_view new_id);

/** Rewrites every character and map reference in a script; true when anything
    changed. */
bool rewrite_script_references(script_document &target,
                               const std::vector<id_pair> &characters,
                               const std::vector<id_pair> &maps);

} // namespace manotete::game::data
