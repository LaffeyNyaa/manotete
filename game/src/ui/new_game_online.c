#include "manotete/game/ui/new_game_online.h"

#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/state_join.h"

bool mano_lobby_host_sync_voice_options(const mano_lobby_host_t *host,
                                        mano_voice_row_state_t *rows) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_settings_t *settings = mano_game_settings(game);
    bool changed = false;

    if (!settings->voice_synthesis && settings->voice_translation) {
        settings->voice_translation = false;
        changed = true;
    }

    rows->tts_checked = settings->voice_synthesis;
    rows->tts_online_checked = true;
    rows->tts_online_enabled = false;
    rows->tts_config_enabled = settings->voice_synthesis;

    rows->mt_checked = settings->voice_translation;
    rows->mt_enabled = settings->voice_synthesis;
    rows->mt_online_checked = settings->online_mt;

    rows->mt_online_enabled =
        settings->voice_translation && *mano_game_translation_available(game);

    rows->mt_config_enabled = settings->online_mt;

    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));

    rows->bots_checked = lobby->bots;
    rows->bots_online_checked = true;
    rows->bots_online_enabled = false;
    rows->bots_config_enabled = lobby->bots;
    return changed;
}

void mano_lobby_host_toggle_voice_row(const mano_lobby_host_t *host,
                                      mano_online_config_dialog_t dialog) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_settings_t *settings = mano_game_settings(game);

    if (dialog == MANO_ONLINE_CONFIG_DIALOG_TTS) {
        settings->voice_synthesis = !settings->voice_synthesis;
    } else if (dialog == MANO_ONLINE_CONFIG_DIALOG_MT) {
        settings->voice_translation = !settings->voice_translation;
    } else {
        mano_lobby_state_t *lobby =
            mano_lobby_form_state(mano_game_lobby(game));

        lobby->bots = !lobby->bots;
    }

    mano_voice_row_state_t rows;
    mano_lobby_host_sync_voice_options(host, &rows);
    mano_game_save_settings(game);
}

void mano_lobby_host_toggle_voice_online(const mano_lobby_host_t *host,
                                         mano_online_config_dialog_t dialog) {
    mano_lobby_host_toggle_online(host, dialog);
}

void mano_lobby_host_open_online_config(const mano_lobby_host_t *host,
                                        const mano_new_game_state_t *state,
                                        mano_online_config_dialog_t dialog) {
    mano_lobby_host_open_config(host, &state->online, dialog);
}

void mano_lobby_host_draw_online_modals(const mano_lobby_host_t *host,
                                        const mano_new_game_state_t *state) {
    mano_lobby_host_draw(host, &state->online,
                         MANO_ONLINE_API_NEW_GAME_VOICES_SCREEN,
                         sizeof(MANO_ONLINE_API_NEW_GAME_VOICES_SCREEN) - 1U);
}

void mano_new_game_online_close_voices(const mano_lobby_host_t *host,
                                       const mano_new_game_state_t *state) {
    (void)host;
    mano_online_api_cancel(&state->online);
}
