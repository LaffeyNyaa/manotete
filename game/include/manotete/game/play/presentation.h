#ifndef MANOTETE_GAME_PLAY_PRESENTATION_H
#define MANOTETE_GAME_PLAY_PRESENTATION_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/play/room.h"

namespace manotete::game::play {
/// The name an utterance is attributed to: the loaded character name when it
/// is available, the wire character name otherwise.
std::string player_name(const player &speaker);

std::array<std::uint8_t, 3> player_color(const player &speaker);

/// Whether a voice source in `source_scene` reaches a listener in
/// `listener_scene`; sounds in the listener's own scene always do. An absent
/// side means the place is unknown, which is just as audible.
bool audible(const room &target, std::optional<std::int32_t> source_scene,
             std::optional<std::int32_t> listener_scene);

/// The two member lists a room snapshot differs across: who stood in the room
/// before, and who stands in it now. A struct so a caller cannot feed the new
/// list to the old and back.
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_PRESENTATION_H
