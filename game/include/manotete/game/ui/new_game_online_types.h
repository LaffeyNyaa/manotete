#ifndef MANOTETE_GAME_UI_NEW_GAME_ONLINE_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_ONLINE_TYPES_H

namespace manotete::game::ui {
/// The enabled and checked states of the speech, translation and computer
/// player rows.
struct voice_row_state {
    /// Speech synthesis runs only on the online API and stores no backend
    /// switch, so its row's online box always reads as on and disabled.
    bool tts_checked = false;

    bool tts_online_checked = false;
    bool tts_online_enabled = false;
    bool tts_config_enabled = false;
    bool mt_checked = false;
    bool mt_enabled = false;
    bool mt_online_checked = false;
    bool mt_online_enabled = false;
    bool mt_config_enabled = false;

    /// The computer players chat only through the online API, so their row's
    /// online switch reads as on and disabled whenever the row shows.
    bool bots_checked = false;

    bool bots_online_checked = false;
    bool bots_online_enabled = false;
    bool bots_config_enabled = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ONLINE_TYPES_H
