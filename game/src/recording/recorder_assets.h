#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"

#include "mano/game/net/protocol.h"
#include "mano/game/play/room.h"
#include "mano/game/recording/definition.h"

namespace mano::game::net {
struct session;
}

namespace mano::game::recording::recorder_detail {

/** The text of one i18n key; shared by the recorder and its asset helpers. */
inline std::string localized(std::string_view key) {
    return std::string(engine::i18n::tr(key));
}

/** One source file copied into a recording, with the asset-relative path it is
    stored under. */
struct asset_copy {
    std::string source;
    std::string rel;
};

/** The recorded map definition and the copies of the assets it references. */
struct map_assets {
    map_definition definition;
    std::vector<asset_copy> copies;
};

/** The recorded character definition and the copies of the assets it
    references. */
struct character_assets {
    character_definition definition;
    std::vector<asset_copy> copies;
};

/** The room state the session currently shows; the broadcast that produced it
    arrived before the recorder existed, so it seeds the journal. */
net::message_room_state initial_room_state(const net::session &session);

/** Resolves the recorded view of the session's runtime map, every local asset
    path replaced by its asset-relative destination. */
map_assets build_map_assets(const net::session &session);

/** Resolves the recorded view of one loaded character; `owner` is the peer the
    room reports for the character's resources. */
character_assets build_character_assets(const net::session &session,
                                        const play::character &character,
                                        std::uint32_t owner);

/** Copies one asset into `recording_directory`; runs on a worker and only
    degrades a recording when the source is missing or unreadable. */
void copy_asset(const std::string &recording_directory, const asset_copy &copy);

} // namespace mano::game::recording::recorder_detail
