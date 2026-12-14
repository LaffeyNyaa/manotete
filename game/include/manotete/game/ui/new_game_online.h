#ifndef MANOTETE_GAME_UI_NEW_GAME_ONLINE_H
#define MANOTETE_GAME_UI_NEW_GAME_ONLINE_H

#include "manotete/game/core/state.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/** The enabled and checked states of the speech, translation and computer
    player rows. */
struct voice_row_state {
    /** Speech synthesis runs only on the online API and stores no backend
        switch, so its row's online box always reads as on and disabled. */
    bool tts_checked = false;

    bool tts_online_checked = false;
    bool tts_online_enabled = false;
    bool tts_config_enabled = false;
    bool mt_checked = false;
    bool mt_enabled = false;
    bool mt_online_checked = false;
    bool mt_online_enabled = false;
    bool mt_config_enabled = false;

    /** The computer players chat only through the online API, so their row's
        online switch reads as on and disabled whenever the row shows. */
    bool bots_checked = false;

    bool bots_online_checked = false;
    bool bots_online_enabled = false;
    bool bots_config_enabled = false;
};

/** Fills the state of the speech, translation and computer player rows,
    dropping a translation that a missing speech synthesis no longer allows;
    returns whether a stored option changed and must be saved. */
bool sync_voice_options(core::state &game, voice_row_state &rows);

/** Applies a click on the main switch of one row. */
void toggle_voice_row(core::state &game, online_config_dialog dialog);

/** Applies a click on the inline online switch of one voice row. */
void toggle_voice_online(core::state &game, online_config_dialog dialog);

/** Opens the online API config modal of `dialog`, refilled from the settings.
 */
void open_online_config(core::state &game, new_game_state &state,
                        online_config_dialog dialog);

/** Draws the online API config and cloned voice modals and applies the results
    of their background voice operations. */
void draw_online_modals(core::state &game, new_game_state &state);

/** Drops the cloned voice and online API dialogs at once, for leaving the
    screen. */
void close_online_voices(new_game_state &state);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ONLINE_H
