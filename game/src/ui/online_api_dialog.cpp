#include "manotete/game/ui/online_api_dialog.h"

#include <cstddef>
#include <iterator>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_dialog_shared.h"
#include "manotete/game/ui/online_modal_fade.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;

namespace fields = online_config_fields;
} // namespace

online_config_modal &
online_dialog_shared_helpers::config_modal(online_api_state &state,
                                           online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return state.tts;
    }

    if (dialog == online_config_dialog::Mt) {
        return state.mt;
    }

    return state.bots;
}

const online_config_modal &config_modal(const online_api_state &state,
                                        online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return state.tts;
    }

    if (dialog == online_config_dialog::Mt) {
        return state.mt;
    }

    return state.bots;
}

online_config_fields::voices
online_dialog_shared_helpers::voices_of(online_api_state &state,
                                        std::string_view screen) {
    return {
        .ids = &state.voices.ids,
        .jobs = &state.voices.jobs,
        .api_key = &state.voices.api_key,
        .screen = screen,
        .session = state.voices.session,
    };
}

bool settled(const online_config_modal &modal) {
    return modal.fade >= 1.0F && !modal.closing;
}

bool settled(const online_voices_modal &modal) {
    return modal.fade >= 1.0F && !modal.closing;
}

void online_dialog_shared_helpers::begin_close(online_config_modal &modal) {
    if (!modal.open || modal.closing) {
        return;
    }

    modal.closing = true;
    modal.provider_open = false;
    modal.model_open = false;
    modal.focus_request = false;
}

void online_dialog_shared_helpers::begin_close(online_voices_modal &modal) {
    if (!modal.open || modal.closing) {
        return;
    }

    modal.closing = true;
    modal.confirm_open = false;
    detail::online_modal_fade::cancel_jobs(modal);
}

void online_dialog_shared_helpers::begin_close_config(
    online_api_state &state, online_config_dialog dialog) {
    online_dialog_shared_helpers::begin_close(
        online_dialog_shared_helpers::config_modal(state, dialog));

    if (state.voices.open) {
        online_dialog_shared_helpers::begin_close(state.voices);
    }
}

void ui::lobby_host::open_config(online_api_state &state,
                                 online_config_dialog dialog) const {
    core::game &game = owner();

    if (online_api_dialog::is_open(state)) {
        return;
    }

    online_config_modal &modal =
        online_dialog_shared_helpers::config_modal(state, dialog);

    modal.open = true;
    modal.closing = false;
    modal.fade = 0.0F;
    modal.provider_open = false;
    modal.model_open = false;
    modal.provider_index = 0;
    modal.model_index = 0;
    modal.focus_request = true;

    if (dialog == online_config_dialog::Tts) {
        modal.key = game.settings().online_tts_key;

        modal.provider_index = fields::provider_index_of(
            fields::stage::Tts, game.settings().online_tts_provider);

        modal.model_index =
            fields::model_index_of(fields::stage::Tts, modal.provider_index,
                                   game.settings().online_tts_model);

        return;
    }

    if (dialog == online_config_dialog::Mt) {
        modal.key = game.settings().online_mt_key;

        modal.provider_index = fields::provider_index_of(
            fields::stage::Mt, game.settings().online_mt_provider);

        modal.model_index =
            fields::model_index_of(fields::stage::Mt, modal.provider_index,
                                   game.settings().online_mt_model);

        return;
    }

    modal.key = game.settings().bots_key;

    modal.provider_index = fields::provider_index_of(
        fields::stage::Bots, game.settings().bots_provider);

    modal.model_index = fields::model_index_of(
        fields::stage::Bots, modal.provider_index, game.settings().bots_model);
}

void online_api_dialog::online_api_dialog_helpers::close(
    online_api_state &state) {
    if (state.voices.confirm_open) {
        state.voices.confirm_open = false;
        return;
    }

    online_config_modal &tts = state.tts;
    online_config_modal &mt = state.mt;
    online_config_modal &bots = state.bots;

    if ((tts.open && (tts.provider_open || tts.model_open)) ||
        (mt.open && (mt.provider_open || mt.model_open)) ||
        (bots.open && (bots.provider_open || bots.model_open))) {
        tts.provider_open = false;
        tts.model_open = false;
        mt.provider_open = false;
        mt.model_open = false;
        bots.provider_open = false;
        bots.model_open = false;

        return;
    }

    if (state.voices.open && !state.voices.closing) {
        online_dialog_shared_helpers::begin_close(state.voices);
        return;
    }

    if (tts.open && !tts.closing) {
        online_dialog_shared_helpers::begin_close_config(
            state, online_config_dialog::Tts);

        return;
    }

    if (mt.open && !mt.closing) {
        online_dialog_shared_helpers::begin_close_config(
            state, online_config_dialog::Mt);

        return;
    }

    if (bots.open && !bots.closing) {
        online_dialog_shared_helpers::begin_close_config(
            state, online_config_dialog::Bots);
    }
}

bool online_api_dialog::is_open(const online_api_state &state) {
    return state.tts.open || state.mt.open || state.bots.open ||
           state.voices.open;
}

void online_api_dialog::online_api_dialog_helpers::cancel(
    online_api_state &state) {
    for (online_config_modal *modal : {&state.tts, &state.mt, &state.bots}) {
        detail::online_modal_fade::release(*modal);
    }

    detail::online_modal_fade::release(state.voices);
}

bool online_api_dialog::online_switch_enabled(const core::game &game,
                                              online_config_dialog dialog) {
    // Translation is the only stage with a local backend, so it is the only one
    // whose switch can move; speech is online-only and the chat has no model of
    // its own to fall back to.
    return dialog == online_config_dialog::Mt && game.translation_available();
}

bool online_api_dialog::online_checked(const core::game &game,
                                       online_config_dialog dialog) {
    return dialog == online_config_dialog::Mt ? game.settings().online_mt
                                              : true;
}

void ui::lobby_host::toggle_online(online_config_dialog dialog) const {
    core::game &game = owner();

    if (!online_api_dialog::online_switch_enabled(game, dialog)) {
        return;
    }

    game.settings().online_mt = !game.settings().online_mt;

    game.save_settings();
}

bool online_api_dialog::dropdown_open(const online_api_state &state,
                                      online_config_dialog dialog) {
    const online_config_modal &modal = config_modal(state, dialog);
    return modal.provider_open || modal.model_open;
}

void online_api_dialog::online_api_dialog_helpers::close_dropdowns(
    online_api_state &state, online_config_dialog dialog) {
    online_config_modal &modal =
        online_dialog_shared_helpers::config_modal(state, dialog);

    modal.provider_open = false;
    modal.model_open = false;
}

void ui::lobby_host::draw(online_api_state &state,
                          std::string_view voices_screen) const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    game.lobby_ui().poll(
        online_dialog_shared_helpers::voices_of(state, voices_screen),
        state.voices.open && !state.voices.closing);

    for (online_config_modal *modal : {&state.tts, &state.mt, &state.bots}) {
        detail::online_modal_fade::advance(frame, *modal);

        if (modal->fade <= 0.0F && modal->closing) {
            detail::online_modal_fade::release(*modal);
        }
    }

    detail::online_modal_fade::advance(frame, state.voices);

    if (state.voices.fade <= 0.0F && state.voices.closing) {
        detail::online_modal_fade::release(state.voices);
    }

    if (state.tts.open) {
        online_dialog_shared_helpers::draw_config_window(
            frame, game, state, online_config_dialog::Tts, voices_screen);
    }

    if (state.mt.open) {
        online_dialog_shared_helpers::draw_config_window(
            frame, game, state, online_config_dialog::Mt, voices_screen);
    }

    if (state.bots.open) {
        online_dialog_shared_helpers::draw_config_window(
            frame, game, state, online_config_dialog::Bots, voices_screen);
    }

    if (state.voices.open || state.voices.confirm_fade > 0.0F) {
        online_dialog_shared_helpers::draw_voices_window(frame, game, state,
                                                         voices_screen);
    }
}
} // namespace manotete::game::ui
