#ifndef MANOTETE_GAME_UI_ONLINE_API_DIALOG_H
#define MANOTETE_GAME_UI_ONLINE_API_DIALOG_H

#include <string_view>

#include "manotete/game/ui/online_api_dialog_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::online_api_dialog {
/// Screen tag of the new-game voice operations.
inline constexpr std::string_view new_game_voices_screen = "new-game-online";

/// Screen tag of the script editor's voice operations.
inline constexpr std::string_view script_editor_voices_screen =
    "script-editor-online";

/// Whether any dialog of `state` still draws, fade out included, so a screen
/// keeps its controls blocked under it.
bool is_open(const online_api_state &state);

/// Whether the stage's online switch reads as on; speech and the computer
/// players chat have no local backend, so only translation reports a stored
/// choice.
bool online_checked(const core::game &game, online_config_dialog dialog);

/// Whether the stage has a local backend to choose at all, so its online switch
/// may be toggled instead of being pinned on.
bool online_switch_enabled(const core::game &game, online_config_dialog dialog);

/// Whether a dropdown of the configuration modal of `dialog` is open.
bool dropdown_open(const online_api_state &state, online_config_dialog dialog);

struct online_api_dialog_helpers {
    /// Closes the topmost dialog of `state`, a dropdown first, then the delete
    /// confirmation, the cloned voice modal and a configuration modal; ignored
    /// while its fade already runs.
    static void close(online_api_state &state);

    /// Marks the queued voice operations unwanted and drops all dialogs at
    /// once, for leaving the screen without waiting for fades.
    static void cancel(online_api_state &state);

    /// Closes the dropdowns of the configuration modal of `dialog`.
    static void close_dropdowns(online_api_state &state,
                                online_config_dialog dialog);
};
} // namespace manotete::game::ui::online_api_dialog

#endif // MANOTETE_GAME_UI_ONLINE_API_DIALOG_H
