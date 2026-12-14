#ifndef MANOTETE_GAME_PLAY_ROOM_HISTORY_INTERNAL_H
#define MANOTETE_GAME_PLAY_ROOM_HISTORY_INTERNAL_H

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/game/play/room.h"

/** The pieces of the room's dialog and history that its own source file shares
    with the room state handling: the display identity of a speaker and the one
    entry point that appends a line to the history panel. */
namespace manotete::game::play {
/** The runtime name and colour follow the loaded character when its id still
    matches the room's, so an edit shows up without a reload and a swapped
    character never keeps a stale identity. */
std::string player_name_of(const player &target);

std::array<std::uint8_t, 3> player_color_of(const player &target);

/** Appends one line, merging it into the last one when the same speaker said
    it again under the same conditions; an empty text appends nothing. */
void append_history(room &target, const player &speaker, std::string_view text,
                    bool distant, std::uint32_t utterance, bool preset_voiced);

/** Text as the room is allowed to hold it: repaired to valid UTF-8, stripped of
    what renders as nothing or overrides direction, and bounded in total and per
    line. Every writer of incoming text runs it once at the entry to the shared
    room model, so a malformed or hostile utterance is settled before any screen
    measures, formats or records it instead of at each draw site. */
std::string sanitize_room_text(std::string_view text);
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_ROOM_HISTORY_INTERNAL_H
