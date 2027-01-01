#include "manotete/game/ui/online_api_dialog.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/settings_types.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_config_window.h"
#include "manotete/game/ui/online_modal_fade.h"
#include "manotete/game/ui/online_voices_window.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_ONLINE_CONFIG_POPUP_HEIGHT 380.0F
#define MANO_ONLINE_VOICES_LIST_MAX 320.0F

static char *copy_text(const char *text) {
    return text == NULL ? NULL : mano_ui_text_duplicate(text, strlen(text));
}

static mano_online_config_modal_t *
config_modal(mano_online_api_state_t *state,
             mano_online_config_dialog_t dialog) {
    switch (dialog) {
    case MANO_ONLINE_CONFIG_DIALOG_TTS:
        return &state->tts;
    case MANO_ONLINE_CONFIG_DIALOG_MT:
        return &state->mt;
    default:
        return &state->bots;
    }
}

static const mano_online_config_modal_t *
config_modal_const(const mano_online_api_state_t *state,
                   mano_online_config_dialog_t dialog) {
    switch (dialog) {
    case MANO_ONLINE_CONFIG_DIALOG_TTS:
        return &state->tts;
    case MANO_ONLINE_CONFIG_DIALOG_MT:
        return &state->mt;
    default:
        return &state->bots;
    }
}

static void release_config(mano_online_config_modal_t *modal) {
    mano_online_modal_fade_release_config(modal);
    free(modal->key);
    modal->key = NULL;
}

static void begin_close_config(mano_online_api_state_t *state,
                               mano_online_config_dialog_t dialog) {
    mano_online_config_modal_t *modal = config_modal(state, dialog);

    if (!modal->open || modal->closing) {
        return;
    }

    modal->closing = true;
    modal->provider.open = false;
    modal->model.open = false;
    modal->focus_request = false;

    if (state->voices.open) {
        state->voices.closing = true;
        state->voices.confirm_open = false;
        mano_online_modal_fade_cancel_jobs(&state->voices);
    }
}

void mano_online_api_state_init(mano_online_api_state_t *state) {
    memset(state, 0, sizeof(*state));

    const mano_fade_t closed = {
        .current = 0.0F, .target = 0.0F, .speed = MANO_ONLINE_MODAL_FADE_SPEED};

    state->tts.fade = closed;
    state->mt.fade = closed;
    state->bots.fade = closed;
    state->voices.fade = closed;
    state->voices.confirm_fade = closed;
}

void mano_online_api_state_destroy(mano_online_api_state_t *state) {
    release_config(&state->tts);
    release_config(&state->mt);
    release_config(&state->bots);
    mano_online_modal_fade_release_voices(&state->voices);
    free(state->label_language);
    state->label_language = NULL;
    mano_text_list_destroy(&state->tts_provider_labels);
    mano_text_list_destroy(&state->mt_provider_labels);
    mano_text_list_destroy(&state->bots_provider_labels);
}

bool mano_online_api_is_open(const mano_online_api_state_t *state) {
    return state->tts.open || state->mt.open || state->bots.open ||
           state->voices.open;
}

bool mano_online_api_dropdown_open(const mano_online_api_state_t *state,
                                   mano_online_config_dialog_t dialog) {
    const mano_online_config_modal_t *modal = config_modal_const(state, dialog);
    return modal->provider.open || modal->model.open;
}

bool mano_online_api_online_checked(const mano_game_t *game,
                                    mano_online_config_dialog_t dialog) {
    const mano_settings_t *settings = mano_game_settings_const(game);

    return dialog == MANO_ONLINE_CONFIG_DIALOG_MT
               ? (settings != NULL && settings->online_mt)
               : true;
}

bool mano_online_api_online_switch_enabled(const mano_game_t *game,
                                           mano_online_config_dialog_t dialog) {
    const bool *available =
        mano_game_translation_available((mano_game_t *)game);

    return dialog == MANO_ONLINE_CONFIG_DIALOG_MT && available != NULL &&
           *available;
}

void mano_online_api_close(mano_online_api_state_t *state) {
    if (state->voices.confirm_open) {
        state->voices.confirm_open = false;
        return;
    }

    const bool dropdown =
        mano_online_api_dropdown_open(state, MANO_ONLINE_CONFIG_DIALOG_TTS) ||
        mano_online_api_dropdown_open(state, MANO_ONLINE_CONFIG_DIALOG_MT) ||
        mano_online_api_dropdown_open(state, MANO_ONLINE_CONFIG_DIALOG_BOTS);

    if (dropdown) {
        for (int index = 0; index < 3; ++index) {
            mano_online_api_close_dropdowns(state,
                                            (mano_online_config_dialog_t)index);
        }

        return;
    }

    if (state->voices.open && !state->voices.closing) {
        state->voices.closing = true;
        state->voices.confirm_open = false;
        mano_online_modal_fade_cancel_jobs(&state->voices);
        return;
    }

    for (int index = 0; index < 3; ++index) {
        const mano_online_config_dialog_t dialog =
            (mano_online_config_dialog_t)index;

        const mano_online_config_modal_t *modal =
            config_modal_const(state, dialog);

        if (modal->open && !modal->closing) {
            begin_close_config(state, dialog);
            return;
        }
    }
}

void mano_online_api_cancel(const mano_online_api_state_t *state) {
    release_config(&state->tts);
    release_config(&state->mt);
    release_config(&state->bots);
    mano_online_modal_fade_release_voices(&state->voices);
}

void mano_online_api_close_dropdowns(const mano_online_api_state_t *state,
                                     mano_online_config_dialog_t dialog) {
    mano_online_config_modal_t *modal = config_modal(state, dialog);
    modal->provider.open = false;
    modal->model.open = false;
}

void mano_lobby_host_open_config(const mano_lobby_host_t *host,
                                 const mano_online_api_state_t *state,
                                 mano_online_config_dialog_t dialog) {
    (void)host;

    if (mano_online_api_is_open(state)) {
        return;
    }

    mano_game_t *game = mano_lobby_host_owner(host);
    const mano_settings_t *settings = mano_game_settings(game);
    mano_online_config_modal_t *modal = config_modal(state, dialog);

    modal->open = true;
    modal->closing = false;
    mano_fade_reset(&modal->fade);
    mano_dropdown_state_sync(&modal->provider, false, 0, 1U);
    mano_dropdown_state_sync(&modal->model, false, 0, 1U);
    modal->focus_request = true;

    const char *key = "";
    const char *provider = "";
    const char *model = "";

    if (settings != NULL) {
        switch (dialog) {
        case MANO_ONLINE_CONFIG_DIALOG_TTS:
            key = settings->online_tts_key;
            provider = settings->online_tts_provider;
            model = settings->online_tts_model;
            break;
        case MANO_ONLINE_CONFIG_DIALOG_MT:
            key = settings->online_mt_key;
            provider = settings->online_mt_provider;
            model = settings->online_mt_model;
            break;
        default:
            key = settings->bots_key;
            provider = settings->bots_provider;
            model = settings->bots_model;
            break;
        }
    }

    free(modal->key);
    modal->key = copy_text(key);
    (void)provider;
    (void)model;
}

void mano_lobby_host_toggle_online(const mano_lobby_host_t *host,
                                   mano_online_config_dialog_t dialog) {
    mano_game_t *game = mano_lobby_host_owner(host);

    if (!mano_online_api_online_switch_enabled(game, dialog)) {
        return;
    }

    mano_settings_t *settings = mano_game_settings(game);

    if (settings != NULL) {
        settings->online_mt = !settings->online_mt;
        mano_game_save_settings(game);
    }
}

void mano_lobby_host_draw(const mano_lobby_host_t *host,
                          const mano_online_api_state_t *state,
                          const char *voices_screen,
                          size_t voices_screen_size) {
    if (state == NULL) {
        return;
    }

    mano_game_t *game = mano_lobby_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const float delta = mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    for (int index = 0; index < 3; ++index) {
        mano_online_config_modal_t *modal =
            config_modal(state, (mano_online_config_dialog_t)index);

        mano_online_modal_fade_advance_config(modal, delta);

        if (mano_fade_released(&modal->fade) && modal->closing) {
            release_config(modal);
        }
    }

    mano_online_modal_fade_advance_voices(&state->voices, delta);

    if (mano_fade_released(&state->voices.fade) && state->voices.closing) {
        mano_online_modal_fade_release_voices(&state->voices);
    }

    for (int index = 0; index < 3; ++index) {
        const mano_online_config_dialog_t dialog =
            (mano_online_config_dialog_t)index;

        if (!config_modal_const(state, dialog)->open) {
            continue;
        }

        mano_online_config_window_draw_popup(
            frame, game, state, dialog, voices_screen, voices_screen_size,
            MANO_ONLINE_CONFIG_POPUP_HEIGHT,
            dialog == MANO_ONLINE_CONFIG_DIALOG_TTS);
    }

    if (state->voices.open || mano_fade_visible(&state->voices.confirm_fade)) {
        mano_online_voices_window_draw_popup(frame, game, state, voices_screen,
                                             voices_screen_size,
                                             MANO_ONLINE_VOICES_LIST_MAX);
    }
}
