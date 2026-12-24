#ifndef MANOTETE_GAME_RECORDING_RECORDER_ASSETS_H
#define MANOTETE_GAME_RECORDING_RECORDER_ASSETS_H

#include <cstdint>
#include <string>
#include <vector>

#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/recording_io.h"

namespace manotete::game::net {
class session;
}

namespace manotete::game::recording::recorder_detail {
/// One source file copied into a recording, with the asset-relative path it is
/// stored under.
struct asset_copy {
    std::string source;
    std::string rel;
};

/// The recorded map definition and the copies of the assets it references.
struct map_assets {
    map_definition definition;
    std::vector<asset_copy> copies;
};

/// The recorded character definition and the copies of the assets it
/// references.
struct character_assets {
    character_definition definition;
    std::vector<asset_copy> copies;
};

/// The room state the session currently shows; the broadcast that produced it
/// arrived before the recorder existed, so it seeds the journal.
/// @throws std::out_of_range on a malformed snapshot; std::bad_alloc on
/// allocation.
net::message_room_state initial_room_state(const net::session &session);

/// Resolves the recorded view of the session's runtime map, every local asset
/// path replaced by its asset-relative destination.
map_assets build_map_assets(const net::session &session);

/// Resolves the recorded view of one loaded character; `owner` is the peer the
/// room reports for the character's resources.
/// @throws std::bad_alloc when resolving the character assets allocates.
character_assets build_character_assets(const net::session &session,
                                        const play::character &character,
                                        std::uint32_t owner);

/// Copies one asset into `recording_directory`; runs on a worker and only
/// degrades a recording when the source is missing or unreadable.
/// @throws std::bad_alloc or std::runtime_error on allocation or file I/O.
void copy_asset(const std::string &recording_directory, const asset_copy &copy);
} // namespace manotete::game::recording::recorder_detail

#endif // MANOTETE_GAME_RECORDING_RECORDER_ASSETS_H
