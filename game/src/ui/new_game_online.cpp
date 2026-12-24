#include "manotete/game/ui/new_game_online.h"

#include "manotete/game/core/game.h"
#include "manotete/game/ui/lobby_host.h"

namespace manotete::game::ui {
bool ui::lobby_host::sync_voice_options(voice_row_state &rows) const {
    core::game &game = owner();
    bool changed = false;

    if (!game.settings().voice_synthesis && game.settings().voice_translation) {
        game.settings().voice_translation = false;
        changed = true;
    }

    rows.tts_checked = game.settings().voice_synthesis;

    // Speech synthesis only runs on the online API and stores no backend
    // switch, so its box is always checked and disabled exactly like the
    // computer players row; only the feature gates its config button.
    rows.tts_online_checked = true;
    rows.tts_online_enabled = false;
    rows.tts_config_enabled = game.settings().voice_synthesis;

    rows.mt_checked = game.settings().voice_translation;
    rows.mt_enabled = game.settings().voice_synthesis;

    // The box shows the stored choice. When the local model is absent the
    // runtime persists it as online once at startup and otherwise disables that
    // stage, so this row never reroutes a backend the player did not pick.
    rows.mt_online_checked = game.settings().online_mt;

    rows.mt_online_enabled =
        game.settings().voice_translation && game.translation_available();

    rows.mt_config_enabled = game.settings().online_mt;

    // The computer players chat only through the online API, so their row's
    // online switch is forced on and disabled; the main switch binds the room
    // configuration that travels with the lobby, not a stored setting.
    rows.bots_checked = game.lobby().state().bots;
    rows.bots_online_checked = true;
    rows.bots_online_enabled = false;
    rows.bots_config_enabled = game.lobby().state().bots;

    return changed;
}

void ui::lobby_host::toggle_voice_row(online_config_dialog dialog) const {
    core::game &game = owner();

    if (dialog == online_config_dialog::Tts) {
        game.settings().voice_synthesis = !game.settings().voice_synthesis;
    } else if (dialog == online_config_dialog::Mt) {
        game.settings().voice_translation = !game.settings().voice_translation;
    } else {
        game.lobby().state().bots = !game.lobby().state().bots;
    }

    voice_row_state rows;
    game.lobby_ui().sync_voice_options(rows);
    game.save_settings();
}

void ui::lobby_host::toggle_voice_online(online_config_dialog dialog) const {
    core::game &game = owner();
    game.lobby_ui().toggle_online(dialog);
}

void ui::lobby_host::open_online_config(new_game_state &state,
                                        online_config_dialog dialog) const {
    core::game &game = owner();
    game.lobby_ui().open_config(state.online, dialog);
}

void ui::lobby_host::draw_online_modals(new_game_state &state) const {
    core::game &game = owner();

    game.lobby_ui().draw(state.online,
                         online_api_dialog::new_game_voices_screen);
}

void new_game_online_helpers::close_online_voices(new_game_state &state) {
    online_api_dialog::online_api_dialog_helpers::cancel(state.online);
}
} // namespace manotete::game::ui
