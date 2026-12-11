#include "manotete/game/ui/online_api_dialog.h"

#include <cstddef>
#include <iterator>
#include <memory>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_dialog_shared.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;

namespace fields = online_config_fields;

constexpr float fade_speed = 8.0f;

/** Advances the fade of one modal towards what its open and closing flags ask
    for. */
void advance(frame_state &frame, online_config_modal &modal) {
    frame.approach(modal.fade,

                   engine::ui::glide{modal.closing || !modal.open ? 0.0f : 1.0f,
                                     fade_speed});
}

void advance(frame_state &frame, online_voices_modal &modal) {
    frame.approach(modal.fade,

                   engine::ui::glide{modal.closing || !modal.open ? 0.0f : 1.0f,
                                     fade_speed});

    frame.approach(
        modal.confirm_fade,
        engine::ui::glide{modal.confirm_open ? 1.0f : 0.0f, fade_speed});
}

/** Releases the state a configuration modal held once its fade out ended;
    since only this function clears `open`, a finished fade out is detected by
    `closing` alone. */
void release(online_config_modal &modal) {
    modal.open = false;
    modal.closing = false;
    modal.fade = 0.0f;
    modal.provider_open = false;
    modal.model_open = false;
    modal.focus_request = false;
}

/** Marks every queued operation unwanted, so a result that outlives its list
    never applies to a later opening. */
void cancel_jobs(online_voices_modal &modal) {
    for (std::unique_ptr<online_voice_job> &job : modal.jobs) {
        job->wanted = false;
    }
}

/** Releases the state a cloned voice modal held once its fade out ended;
    since only this function clears `open`, a finished fade out is detected by
    `closing` alone. */
void release(online_voices_modal &modal) {
    cancel_jobs(modal);

    modal.open = false;
    modal.closing = false;
    modal.fade = 0.0f;
    modal.confirm_open = false;
    modal.confirm_fade = 0.0f;
    modal.api_key.clear();
    modal.ids.clear();
    modal.jobs.clear();
}
} // namespace

online_config_modal &config_modal(online_api_state &state,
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

online_config_fields::voices voices_of(online_api_state &state,
                                       std::string_view screen) {
    return {state.voices.ids, state.voices.jobs, state.voices.api_key, screen,
            state.voices.session};
}

bool settled(const online_config_modal &modal) {
    return modal.fade >= 1.0f && !modal.closing;
}

bool settled(const online_voices_modal &modal) {
    return modal.fade >= 1.0f && !modal.closing;
}

void begin_close(online_config_modal &modal) {
    if (!modal.open || modal.closing) {
        return;
    }

    modal.closing = true;
    modal.provider_open = false;
    modal.model_open = false;
    modal.focus_request = false;
}

void begin_close(online_voices_modal &modal) {
    if (!modal.open || modal.closing) {
        return;
    }

    modal.closing = true;
    modal.confirm_open = false;
    cancel_jobs(modal);
}

void begin_close_config(online_api_state &state, online_config_dialog dialog) {
    begin_close(config_modal(state, dialog));

    if (state.voices.open) {
        begin_close(state.voices);
    }
}

void online_api_dialog::open_config(core::state &game, online_api_state &state,
                                    online_config_dialog dialog) {
    if (is_open(state)) {
        return;
    }

    online_config_modal &modal = config_modal(state, dialog);

    modal.open = true;
    modal.closing = false;
    modal.fade = 0.0f;
    modal.provider_open = false;
    modal.model_open = false;
    modal.provider_index = 0;
    modal.model_index = 0;
    modal.focus_request = true;

    if (dialog == online_config_dialog::Tts) {
        modal.key = game.settings.online_tts_key;

        modal.provider_index = fields::provider_index_of(
            fields::stage::Tts, game.settings.online_tts_provider);

        modal.model_index =
            fields::model_index_of(fields::stage::Tts, modal.provider_index,
                                   game.settings.online_tts_model);

        return;
    }

    if (dialog == online_config_dialog::Mt) {
        modal.key = game.settings.online_mt_key;

        modal.provider_index = fields::provider_index_of(
            fields::stage::Mt, game.settings.online_mt_provider);

        modal.model_index =
            fields::model_index_of(fields::stage::Mt, modal.provider_index,
                                   game.settings.online_mt_model);

        return;
    }

    modal.key = game.settings.bots_key;

    modal.provider_index = fields::provider_index_of(
        fields::stage::Bots, game.settings.bots_provider);

    modal.model_index = fields::model_index_of(
        fields::stage::Bots, modal.provider_index, game.settings.bots_model);
}

void online_api_dialog::close(online_api_state &state) {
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
        begin_close(state.voices);

        return;
    }

    if (tts.open && !tts.closing) {
        begin_close_config(state, online_config_dialog::Tts);

        return;
    }

    if (mt.open && !mt.closing) {
        begin_close_config(state, online_config_dialog::Mt);

        return;
    }

    if (bots.open && !bots.closing) {
        begin_close_config(state, online_config_dialog::Bots);
    }
}

bool online_api_dialog::is_open(const online_api_state &state) {
    return state.tts.open || state.mt.open || state.bots.open ||
           state.voices.open;
}

void online_api_dialog::cancel(online_api_state &state) {
    for (online_config_modal *modal : {&state.tts, &state.mt, &state.bots}) {
        release(*modal);
    }

    release(state.voices);
}

bool &online_api_dialog::online_flag(core::state &game,
                                     online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return game.settings.online_tts;
    }

    if (dialog == online_config_dialog::Mt) {
        return game.settings.online_mt;
    }

    return game.settings.bots;
}

bool online_api_dialog::online_switch_enabled(const core::state &game,
                                              online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return game.inference_available;
    }

    if (dialog == online_config_dialog::Mt) {
        return game.translation_available;
    }

    return false;
}

bool online_api_dialog::online_checked(const core::state &game,
                                       online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return game.settings.online_tts || !game.inference_available;
    }

    if (dialog == online_config_dialog::Mt) {
        return game.settings.online_mt || !game.translation_available;
    }

    return true;
}

void online_api_dialog::toggle_online(core::state &game,
                                      online_config_dialog dialog) {
    if (!online_switch_enabled(game, dialog)) {
        return;
    }

    online_flag(game, dialog) = !online_flag(game, dialog);

    core::save_settings(game);
}

bool online_api_dialog::dropdown_open(const online_api_state &state,
                                      online_config_dialog dialog) {
    const online_config_modal &modal = config_modal(state, dialog);

    return modal.provider_open || modal.model_open;
}

void online_api_dialog::close_dropdowns(online_api_state &state,
                                        online_config_dialog dialog) {
    online_config_modal &modal = config_modal(state, dialog);

    modal.provider_open = false;
    modal.model_open = false;
}

void online_api_dialog::draw(core::state &game, online_api_state &state,
                             std::string_view voices_screen) {
    frame_state &frame = game.ui->frame();

    fields::poll(game, voices_of(state, voices_screen),
                 state.voices.open && !state.voices.closing);

    for (online_config_modal *modal : {&state.tts, &state.mt, &state.bots}) {
        advance(frame, *modal);

        if (modal->fade <= 0.0f && modal->closing) {
            release(*modal);
        }
    }

    advance(frame, state.voices);

    if (state.voices.fade <= 0.0f && state.voices.closing) {
        release(state.voices);
    }

    if (state.tts.open) {
        draw_config_window(frame, game, state, online_config_dialog::Tts,
                           voices_screen);
    }

    if (state.mt.open) {
        draw_config_window(frame, game, state, online_config_dialog::Mt,
                           voices_screen);
    }

    if (state.bots.open) {
        draw_config_window(frame, game, state, online_config_dialog::Bots,
                           voices_screen);
    }

    if (state.voices.open || state.voices.confirm_fade > 0.0f) {
        draw_voices_window(frame, game, state, voices_screen);
    }
}
} // namespace manotete::game::ui
