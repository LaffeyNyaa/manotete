#ifndef MANOTETE_GAME_UI_ONLINE_API_DIALOG_H
#define MANOTETE_GAME_UI_ONLINE_API_DIALOG_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
struct online_voice_job {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    bool wanted = false;
};

enum class online_config_dialog : std::uint8_t { Tts, Mt, Bots };

struct online_config_modal {
    bool open = false;
    bool closing = false;
    float fade = 0.0F;
    bool provider_open = false;
    int provider_index = 0;
    bool model_open = false;
    int model_index = 0;
    std::string key;
    bool focus_request = false;
};

struct online_voices_modal {
    bool open = false;
    bool closing = false;
    float fade = 0.0F;
    bool confirm_open = false;
    float confirm_fade = 0.0F;
    std::string api_key;
    std::vector<std::string> ids;
    std::vector<std::unique_ptr<online_voice_job>> jobs;
    std::uint64_t session = 0;
};

/// Per-screen state of the shared online API dialogs. Both the new-game screen
/// and the script editor own one copy, so one implementation draws both.
struct online_api_state {
    online_config_modal tts;
    online_config_modal mt;

    /// The computer players' chat model window; the new-game screen owns it,
    /// so the script editor never opens it.
    online_config_modal bots;

    online_voices_modal voices;
    std::string label_language;
    std::vector<std::string> tts_provider_labels;
    std::vector<std::string> mt_provider_labels;
    std::vector<std::string> bots_provider_labels;
};

namespace online_api_dialog {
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
} // namespace online_api_dialog
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ONLINE_API_DIALOG_H
