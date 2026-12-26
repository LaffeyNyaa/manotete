#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_COMMIT_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_COMMIT_H

#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;

/// Commitment of the preset modal: it validates the draft list, opens the modal
/// on a snapshot and deletes the recorded voices nothing references any more.
struct character_edit_presets_commit {
    /// Whether every preset can be committed: at most `max_presets` entries,
    /// each with a unique trimmed name and a non-empty speech text, all within
    /// their byte capacities. Reports the first problem in the modal's message
    /// line.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param entry Single element of the caller's collection, read only.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool presets_valid(core::game &game, const data::character &entry);

    /// Removes one stored voice file, keeping its absence silent.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param relative Stored path of the voice inside the character folder.
    static void remove_voice_file(core::game &game, std::string_view relative);

    /// Deletes the given stored voice paths that no preset references any more,
    /// so a replaced or removed voice never leaves its file behind.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param entry Single element of the caller's collection, read only.
    /// @param candidates Read-only std::vector<std::string> borrowed for the
    /// call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    remove_unreferenced_voices(core::game &game, const data::character &entry,
                               const std::vector<std::string> &candidates);

    /// Opens the modal on a snapshot of the stored presets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    static void open_presets_modal(core::game &game, frame &frame);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_COMMIT_H
