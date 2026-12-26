#ifndef MANOTETE_GAME_PLAY_ROOM_HISTORY_PANEL_H
#define MANOTETE_GAME_PLAY_ROOM_HISTORY_PANEL_H

#include <string_view>

#include "manotete/game/play/room.h"

namespace manotete::game::play::detail {
/// The history panel's bookkeeping: one entry point per write, plus the trim
/// and revision bump every writer shares so a live and a restored line land in
/// the panel the same way.
struct room_history_panel {
    /// Appends `text` as a continuation line when the merged body still fits
    /// one wire field; false leaves the caller to start a new entry.
    /// @param line Zero-based line index.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @return True when the operation succeeded; false on refusal or failure.
    static bool append_merged_line(history_line &line, std::string_view text);

    /// A room seeds itself from the clock only when no caller carried a
    /// revision over, so two unrelated rooms never hand out the same revision.
    /// @param target Destination selected by the current layout or request.
    static void bump_history_revision(room &target);

    /// Pushes one entry and trims the oldest line once the panel is full.
    /// @param target Destination selected by the current layout or request.
    /// @param entry History row moved into the panel.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void push_history_entry(room &target, history_line entry);
};
} // namespace manotete::game::play::detail

#endif // MANOTETE_GAME_PLAY_ROOM_HISTORY_PANEL_H
