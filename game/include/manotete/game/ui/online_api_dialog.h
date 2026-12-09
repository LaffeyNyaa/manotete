#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {

/** One queued DashScope cloned-voice list or voice delete operation. */
struct online_voice_job {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    bool wanted = false;
};

/** The online configuration modal of one voice or chat stage. */
enum class online_config_dialog { Tts, Mt, Bots };

/** The draft and fade state of one online configuration modal. */
struct online_config_modal {
    bool open = false;
    bool closing = false;
    float fade = 0.0f;
    bool provider_open = false;
    int provider_index = 0;
    bool model_open = false;
    int model_index = 0;
    std::string key;
    bool focus_request = false;
};

/** The fade, list and delete confirmation state of the cloned voice modal. */
struct online_voices_modal {
    bool open = false;
    bool closing = false;
    float fade = 0.0f;
    bool confirm_open = false;
    float confirm_fade = 0.0f;
    std::string api_key;
    std::vector<std::string> ids;
    std::vector<std::unique_ptr<online_voice_job>> jobs;
    std::uint64_t session = 0;
};

/** Per-screen state of the shared online API dialogs. Both the new-game screen
    and the script editor own one copy, so one implementation draws both. */
struct online_api_state {
    online_config_modal tts;
    online_config_modal mt;

    /** The computer players' chat model window; the new-game screen owns it,
        so the script editor never opens it. */
    online_config_modal bots;

    online_voices_modal voices;
    std::string label_language;
    std::vector<std::string> tts_provider_labels;
    std::vector<std::string> mt_provider_labels;
    std::vector<std::string> bots_provider_labels;
};

namespace online_api_dialog {

/** Screen tag of the new-game voice operations. */
inline constexpr std::string_view new_game_voices_screen = "new-game-online";

/** Screen tag of the script editor's voice operations. */
inline constexpr std::string_view script_editor_voices_screen =
    "script-editor-online";

/** Opens the configuration modal of `dialog` with a draft filled from the
    settings; ignored while any dialog of `state` already shows. */
void open_config(core::state &game, online_api_state &state,
                 online_config_dialog dialog);

/** Closes the topmost dialog of `state`, a dropdown first, then the delete
    confirmation, the cloned voice modal and a configuration modal; ignored
    while its fade already runs. */
void close(online_api_state &state);

/** Whether any dialog of `state` still draws, fade out included, so a screen
    keeps its controls blocked under it. */
bool is_open(const online_api_state &state);

/** Marks the queued voice operations unwanted and drops all dialogs at once,
    for leaving the screen without waiting for fades. */
void cancel(online_api_state &state);

/** Advances the fades, polls the voice operations and draws the dialogs over
    the screen; `voices_screen` tags this screen's voice operations. Call it
    every frame while the screen exists, even with no dialog open, so every
    finished operation always meets its opening. */
void draw(core::state &game, online_api_state &state,
          std::string_view voices_screen);

/** The stored online flag of a stage, so both screens toggle the setting the
    engine reads; the bots stage has no local backend, so its stored enable
    flag is only ever read back. */
bool &online_flag(core::state &game, online_config_dialog dialog);

/** Whether the stage's online switch reads as on; a missing local backend
    forces it on without overwriting the stored flag. */
bool online_checked(const core::state &game, online_config_dialog dialog);

/** Whether the stage still has a local backend, so its online switch may be
    toggled instead of being forced on. */
bool online_switch_enabled(const core::state &game,
                           online_config_dialog dialog);

/** Applies a click on a stage's online switch and persists it at once; ignored
    while the local backend is missing. */
void toggle_online(core::state &game, online_config_dialog dialog);

/** Whether a dropdown of the configuration modal of `dialog` is open. */
bool dropdown_open(const online_api_state &state, online_config_dialog dialog);

/** Closes the dropdowns of the configuration modal of `dialog`. */
void close_dropdowns(online_api_state &state, online_config_dialog dialog);

} // namespace online_api_dialog

} // namespace manotete::game::ui
