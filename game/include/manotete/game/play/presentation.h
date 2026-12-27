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

/// The runtime name and colour follow the loaded character when its id still
/// matches the room's, so an edit shows up without a reload and a swapped
/// character never keeps a stale identity.
/// @param target Room member whose display identity is resolved.
/// @return The sanitized display name or colour of the member.
std::string player_name_of(const player &target);

/// @param target Room member whose display identity is resolved.
/// @return The RGB colour the member's character carries.
std::array<std::uint8_t, 3> player_color_of(const player &target);

/// Text as the room is allowed to hold it: repaired to valid UTF-8, stripped of
/// what renders as nothing or overrides direction, and bounded in total and per
/// line. Every writer of incoming text runs it once at the entry to the shared
/// room model, so a malformed or hostile utterance is settled before any screen
/// measures, formats or records it instead of at each draw site.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return The sanitized text.
std::string sanitize_room_text(std::string_view text);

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
