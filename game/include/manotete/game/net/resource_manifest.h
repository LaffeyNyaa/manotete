#ifndef MANOTETE_GAME_NET_RESOURCE_MANIFEST_H
#define MANOTETE_GAME_NET_RESOURCE_MANIFEST_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol.h"

/// The one spelling of every path the room's resources live at and the one
/// walk over what a character or map package carries, so publishing, offering
/// and bot file lists never drift apart on what belongs to a package.
namespace manotete::game::net {
/// One resource a package carries: its wire kind and the relative path the
/// data library resolves it under.
struct manifest_file {
    resource_kind kind = resource_kind::CharacterJson;
    std::string rel;
};

/// The relative path of one character's document.
std::string character_json_rel(std::string_view id);

/// The relative path of one map's document.
std::string map_json_rel(std::string_view id);

/// The relative path of one script's document.
std::string script_json_rel(std::string_view id);

/// Every file one character's package carries: its document first, then the
/// sprites, voice sample and preset recordings its document names.
std::vector<manifest_file>
character_manifest(const data::character &character_data);

/// Every file one map's package carries: its document first, then the
/// thumbnail, scene images and music tracks the map names.
std::vector<manifest_file> room_manifest(const data::map &map_data);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_RESOURCE_MANIFEST_H
