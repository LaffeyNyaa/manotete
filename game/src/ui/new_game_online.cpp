#include "manotete/game/ui/new_game_online.h"

#include "manotete/game/core/state.h"

namespace manotete::game::ui {
bool sync_voice_options(core::state &game, voice_row_state &rows) {
    bool changed = false;

    if (!game.settings.voice_synthesis && game.settings.voice_translation) {
        game.settings.voice_translation = false;
        changed = true;
    }

    rows.tts_checked = game.settings.voice_synthesis;

    // Speech synthesis only runs on the online API and stores no backend
    // switch, so its box is always checked and disabled exactly like the
    // computer players row; only the feature gates its config button.
    rows.tts_online_checked = true;
    rows.tts_online_enabled = false;
    rows.tts_config_enabled = game.settings.voice_synthesis;

    rows.mt_checked = game.settings.voice_translation;
    rows.mt_enabled = game.settings.voice_synthesis;

    // The box shows the stored choice. When the local model is absent the
    // runtime persists it as online once at startup and otherwise disables that
    // stage, so this row never reroutes a backend the player did not pick.
    rows.mt_online_checked = game.settings.online_mt;

    rows.mt_online_enabled =
        game.settings.voice_translation && game.translation_available;

    rows.mt_config_enabled = game.settings.online_mt;

    // The computer players chat only through the online API, so their row's
    // online switch is forced on and disabled; the main switch binds the room
    // configuration that travels with the lobby, not a stored setting.
    rows.bots_checked = game.lobby.bots;
    rows.bots_online_checked = true;
    rows.bots_online_enabled = false;
    rows.bots_config_enabled = game.lobby.bots;

    return changed;
}

void toggle_voice_row(core::state &game, online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        game.settings.voice_synthesis = !game.settings.voice_synthesis;
    } else if (dialog == online_config_dialog::Mt) {
        game.settings.voice_translation = !game.settings.voice_translation;
    } else {
        game.lobby.bots = !game.lobby.bots;
    }

    voice_row_state rows;
    sync_voice_options(game, rows);
    core::save_settings(game);
}

void toggle_voice_online(core::state &game, online_config_dialog dialog) {
    online_api_dialog::toggle_online(game, dialog);
}

void open_online_config(core::state &game, new_game_state &state,
                        online_config_dialog dialog) {
    online_api_dialog::open_config(game, state.online, dialog);
}

void draw_online_modals(core::state &game, new_game_state &state) {
    online_api_dialog::draw(game, state.online,
                            online_api_dialog::new_game_voices_screen);
}

void close_online_voices(new_game_state &state) {
    online_api_dialog::cancel(state.online);
}
} // namespace manotete::game::ui
