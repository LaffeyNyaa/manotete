#include "mano/game/ui/online_api_dialog.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/online/dashscope.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"

#include "online_config_fields.h"

namespace mano::game::ui {

namespace {

using engine::ui::button_style;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace fields = online_config_fields;
namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

constexpr float fade_speed = 8.0f;

fields::stage stage_of(online_config_dialog dialog) {
    return dialog == online_config_dialog::Tts ? fields::stage::Tts
                                               : fields::stage::Mt;
}

fields::labels labels_of(online_api_state &state) {
    return {state.label_language, state.provider_labels, state.tts_model_labels,
            state.mt_model_labels};
}

fields::voices voices_of(online_api_state &state, std::string_view screen) {
    return {state.voices.ids, state.voices.jobs, state.voices.api_key, screen,
            state.voices.session};
}

fields::form form_of(online_api_state &state, online_config_dialog dialog) {
    const bool tts = dialog == online_config_dialog::Tts;

    return {tts ? state.tts.provider_open : state.mt.provider_open,
            tts ? state.tts.provider_index : state.mt.provider_index,
            tts ? state.tts.model_open : state.mt.model_open,
            tts ? state.tts.model_index : state.mt.model_index,
            tts ? state.tts.key : state.mt.key};
}

online_config_modal &modal_of(online_api_state &state,
                              online_config_dialog dialog) {
    return dialog == online_config_dialog::Tts ? state.tts : state.mt;
}

const online_config_modal &modal_of(const online_api_state &state,
                                    online_config_dialog dialog) {
    return dialog == online_config_dialog::Tts ? state.tts : state.mt;
}

/** Whether a modal shows fully and accepts input; closing counts as no input
    at once, before its fade reaches zero. */
bool settled(const online_config_modal &modal) {
    return modal.fade >= 1.0f && !modal.closing;
}

bool settled(const online_voices_modal &modal) {
    return modal.fade >= 1.0f && !modal.closing;
}

void advance(frame_state &frame, online_config_modal &modal) {
    frame.approach(modal.fade, modal.closing || !modal.open ? 0.0f : 1.0f,
                   fade_speed);
}

void advance(frame_state &frame, online_voices_modal &modal) {
    frame.approach(modal.fade, modal.closing || !modal.open ? 0.0f : 1.0f,
                   fade_speed);

    frame.approach(modal.confirm_fade, modal.confirm_open ? 1.0f : 0.0f,
                   fade_speed);
}

/** Releases the state a configuration modal held once its fade out ended;
    since only this function clears `open`, a finished fade out is detected
    by `closing` alone. */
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
    since only this function clears `open`, a finished fade out is detected
    by `closing` alone. */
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

void begin_close(online_voices_modal &modal) {
    if (!modal.open || modal.closing) {
        return;
    }

    modal.closing = true;
    modal.confirm_open = false;
    cancel_jobs(modal);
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

void begin_close_config(online_api_state &state, online_config_dialog dialog) {
    begin_close(modal_of(state, dialog));

    if (state.voices.open) {
        begin_close(state.voices);
    }
}

void open_voices(core::state &game, online_api_state &state,
                 const std::string &key, std::string_view screen) {
    online_voices_modal &modal = state.voices;

    modal.open = true;
    modal.closing = false;
    modal.fade = 0.0f;
    modal.confirm_open = false;
    modal.confirm_fade = 0.0f;
    ++modal.session;

    state.tts.provider_open = false;
    state.tts.model_open = false;
    state.mt.provider_open = false;
    state.mt.model_open = false;

    fields::reload(game, voices_of(state, screen), key);
}

rect voices_button_box(frame_state &frame, const rect &content, float top,
                       float &model_trailing) {
    const row_boxes model_row =
        split_row(content, top + row_gap + engine::ui::row_height);

    const std::string_view voices_text = i18n::tr(i18n::key::roomClonedVoices);

    const engine::ui::text_style style =
        fields::make_text_style(fields::small_button_size, theme::body_text,
                                text_align::Center, engine::ui::row_height);

    const float width = frame.text->measure(voices_text, style) +
                        (fields::voices_button_padding + theme::stroke) * 2.0f;

    model_trailing = width + fields::buttons_gap;

    return {model_row.control.right() - width, model_row.control.y, width,
            engine::ui::row_height};
}

void draw_config_popup(frame_state &frame, core::state &game,
                       online_api_state &state, online_config_dialog dialog,
                       std::string_view screen);

void draw_voices_popup(frame_state &frame, core::state &game,
                       online_api_state &state, std::string_view screen);

} // namespace

void online_api_dialog::open_config(core::state &game, online_api_state &state,
                                    online_config_dialog dialog) {
    if (is_open(state)) {
        return;
    }

    online_config_modal &modal = modal_of(state, dialog);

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

        for (std::size_t index = 0; index < std::size(fields::tts_model_ids);
             ++index) {
            if (game.settings.online_tts_model ==
                fields::tts_model_ids[index]) {
                modal.model_index = static_cast<int>(index);
                break;
            }
        }

        return;
    }

    modal.key = game.settings.online_mt_key;
}

void online_api_dialog::close(online_api_state &state) {
    if (state.voices.confirm_open) {
        state.voices.confirm_open = false;
        return;
    }

    online_config_modal &tts = state.tts;
    online_config_modal &mt = state.mt;

    if ((tts.open && (tts.provider_open || tts.model_open)) ||
        (mt.open && (mt.provider_open || mt.model_open))) {
        tts.provider_open = false;
        tts.model_open = false;
        mt.provider_open = false;
        mt.model_open = false;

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
    }
}

bool online_api_dialog::is_open(const online_api_state &state) {
    return state.tts.open || state.mt.open || state.voices.open;
}

void online_api_dialog::cancel(online_api_state &state) {
    for (online_config_modal *modal : {&state.tts, &state.mt}) {
        release(*modal);
    }

    release(state.voices);
}

bool &online_api_dialog::online_flag(core::state &game,
                                     online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return game.settings.online_tts;
    }

    return game.settings.online_mt;
}

bool online_api_dialog::online_switch_enabled(const core::state &game,
                                              online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return game.inference_available;
    }

    return game.translation_available;
}

bool online_api_dialog::online_checked(const core::state &game,
                                       online_config_dialog dialog) {
    const bool stored = dialog == online_config_dialog::Tts
                            ? game.settings.online_tts
                            : game.settings.online_mt;

    return stored || !online_switch_enabled(game, dialog);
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
    const online_config_modal &modal = modal_of(state, dialog);

    return modal.provider_open || modal.model_open;
}

void online_api_dialog::close_dropdowns(online_api_state &state,
                                        online_config_dialog dialog) {
    online_config_modal &modal = modal_of(state, dialog);

    modal.provider_open = false;
    modal.model_open = false;
}

void online_api_dialog::draw(core::state &game, online_api_state &state,
                             std::string_view voices_screen) {
    frame_state &frame = game.ui->frame();

    fields::poll(game, voices_of(state, voices_screen),
                 state.voices.open && !state.voices.closing);

    for (online_config_modal *modal : {&state.tts, &state.mt}) {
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
        draw_config_popup(frame, game, state, online_config_dialog::Tts,
                          voices_screen);
    }

    if (state.mt.open) {
        draw_config_popup(frame, game, state, online_config_dialog::Mt,
                          voices_screen);
    }

    if (state.voices.open || state.voices.confirm_fade > 0.0f) {
        draw_voices_popup(frame, game, state, voices_screen);
    }
}

namespace {

void draw_config_popup(frame_state &frame, core::state &game,
                       online_api_state &state, online_config_dialog dialog,
                       std::string_view screen) {
    const float height = dialog_content_top + row_gap + fields::form_height +
                         fields::footer_gap + fields::footer_height +
                         dialog_padding + theme::stroke;

    const bool tts = dialog == online_config_dialog::Tts;

    frame.popups.push_back([&frame, &game, &state, dialog, height, tts,
                            screen] {
        online_config_modal &modal = modal_of(state, dialog);

        if (!modal.open) {
            return;
        }

        const fields::stage which = stage_of(dialog);
        const float opacity = std::clamp(modal.fade, 0.0f, 1.0f);

        engine::ui::modal_backdrop(frame, opacity);

        const rect panel{(frame.dp_width - fields::panel_width) * 0.5f,
                         (frame.dp_height - height) * 0.5f, fields::panel_width,
                         height};

        std::optional<input_block> guard;

        if (!settled(modal) || state.voices.open) {
            guard.emplace(frame);
        }

        const rect content =
            dialog_panel(frame, panel,
                         i18n::tr(tts ? i18n::key::roomConfigureOnlineTts
                                      : i18n::key::roomConfigureOnlineApi),
                         opacity);

        fields::sync_labels(labels_of(state));

        const fields::labels options = labels_of(state);

        const float top = content.y + row_gap;

        const fields::form value = form_of(state, dialog);

        panel_block panels(frame);

        float model_trailing = 0.0f;

        if (tts) {
            const rect voices_box =
                voices_button_box(frame, content, top, model_trailing);

            const std::string_view voices_text =
                i18n::tr(i18n::key::roomClonedVoices);

            button_style voices_style;
            voices_style.font_size = fields::small_button_size;
            voices_style.alpha = opacity;

            voices_style.disabled =
                engine::online::resolve_api_key(
                    std::string(engine::online::dashscope_provider_id),
                    modal.key)
                    .empty();

            if (engine::ui::button(frame, widget_key("online-voice-list"),
                                   voices_box, voices_text, voices_style)) {
                open_voices(game, state, modal.key, screen);
            }
        }

        const fields::form_draw drawn =
            fields::draw_form(frame, options, which, value, content, top,
                              model_trailing, opacity);

        panels.cover(value.provider_open, drawn.provider_box,
                     options.providers.size());

        panels.cover(value.model_open, drawn.model_box,
                     tts ? options.tts_models.size()
                         : options.mt_models.size());

        if (modal.focus_request && !frame.mouse_down) {
            frame.focus_id = fields::key_id(which);
            modal.focus_request = false;
        }

        const rect footer{content.x, drawn.bottom + fields::footer_gap,
                          content.w, fields::footer_height};

        const engine::ui::widget_id confirm_id =
            widget_key(tts ? "online-tts-confirm" : "online-mt-confirm");

        const engine::ui::widget_id cancel_id =
            widget_key(tts ? "online-tts-cancel" : "online-mt-cancel");

        const dialog_action action =
            dialog_footer(frame, footer, i18n::tr(i18n::key::commonOk),
                          i18n::tr(i18n::key::commonCancel), false, true,
                          opacity, confirm_id, cancel_id);

        bool confirmed = action == dialog_action::Confirm;
        bool cancelled = action == dialog_action::Cancel;

        if (settled(modal) && !state.voices.open && enter_pressed(frame)) {
            confirmed = true;
        }

        if (confirmed) {
            const std::string provider =
                std::string(engine::online::dashscope_provider_id);

            if (tts) {
                game.settings.online_tts_provider = provider;

                game.settings.online_tts_model =
                    std::string(fields::tts_model_ids[static_cast<std::size_t>(
                        modal.model_index)]);

                game.settings.online_tts_key = modal.key;
            } else {
                game.settings.online_mt_provider = provider;

                game.settings.online_mt_model =
                    std::string(engine::online::dashscope_mt_model_id);

                game.settings.online_mt_key = modal.key;
            }

            core::save_settings(game);
        }

        if (confirmed || cancelled) {
            if (frame.focus_id == fields::key_id(which)) {
                frame.focus_id = 0;
            }

            begin_close_config(state, dialog);

            return;
        }

        if (!state.voices.open) {
            fields::draw_panels(frame, options, which, value, content, top,
                                model_trailing, opacity);
        }
    });
}

/** Whether the delete-all button may be pressed, so its disabled look and its
    click share one rule. */
bool delete_all_enabled(const fields::voices &value) {
    return !fields::busy(value) && !value.ids.empty();
}

void draw_voices_popup(frame_state &frame, core::state &game,
                       online_api_state &state, std::string_view screen) {
    online_voices_modal &modal = state.voices;

    const fields::voices value = voices_of(state, screen);
    const bool fetching = fields::fetching(value);
    const std::size_t rows = modal.ids.size();

    const float rows_height = fields::list_height(rows);

    const float list_height =
        rows == 0 || fetching ? fields::voice_empty_height
                              : std::min(fields::voice_list_max, rows_height);

    const float height = dialog_content_top + 8.0f + list_height +
                         fields::footer_gap + fields::footer_height +
                         dialog_padding + theme::stroke;

    frame.popups.push_back([&frame, &game, &state, height, screen] {
        online_voices_modal &voices = state.voices;

        if (voices.fade <= 0.0f) {
            return;
        }

        const float opacity = std::clamp(voices.fade, 0.0f, 1.0f);
        const fields::voices voice_fields = voices_of(state, screen);

        const bool confirm_active =
            voices.confirm_open || voices.confirm_fade > 0.0f;

        engine::ui::modal_backdrop(frame, opacity);

        const rect panel{(frame.dp_width - fields::voice_panel_width) * 0.5f,
                         (frame.dp_height - height) * 0.5f,
                         fields::voice_panel_width, height};

        const rect content = dialog_panel(
            frame, panel, i18n::tr(i18n::key::roomClonedVoices), opacity);

        std::optional<input_block> guard;

        if (!settled(voices) || confirm_active) {
            guard.emplace(frame);
        }

        const std::string_view delete_all_text =
            i18n::tr(i18n::key::roomVoiceDeleteAll);

        const engine::ui::text_style delete_all_style =
            fields::make_text_style(fields::small_button_size, theme::body_text,
                                    text_align::Center, dialog_title_height);

        const float delete_all_width =
            frame.text->measure(delete_all_text, delete_all_style) +
            (fields::voice_delete_padding + theme::stroke) * 2.0f;

        button_style delete_all_button;
        delete_all_button.danger = true;
        delete_all_button.font_size = fields::small_button_size;
        delete_all_button.disabled = !delete_all_enabled(voice_fields);
        delete_all_button.alpha = opacity;

        const float title_y = content.y - dialog_title_height -
                              dialog_title_padding - theme::stroke;

        if (engine::ui::button(frame, widget_key("roomVoiceDeleteAll"),

                               {content.right() - delete_all_width, title_y,
                                delete_all_width, dialog_title_height},

                               delete_all_text, delete_all_button)) {
            voices.confirm_open = true;
        }

        const float voices_list_height =
            height - dialog_content_top - 8.0f - fields::footer_gap -
            fields::footer_height - dialog_padding - theme::stroke;

        const rect list_box{content.x, content.y + 8.0f, content.w,
                            voices_list_height};

        const bool new_game =
            screen == online_api_dialog::new_game_voices_screen;

        fields::draw_voice_list(
            frame, game, voice_fields,
            new_game ? "new-voice-rows" : "script-voice-rows",
            new_game ? "new-voice-delete" : "script-voice-delete", list_box,
            opacity);

        const rect footer{content.x, list_box.bottom() + fields::footer_gap,
                          content.w, fields::footer_height};

        const std::string_view cancel_text = i18n::tr(i18n::key::commonCancel);

        const engine::ui::text_style cancel_style =
            fields::make_text_style(fields::small_button_size, theme::body_text,
                                    text_align::Center, fields::footer_height);

        const float cancel_width =
            frame.text->measure(cancel_text, cancel_style) +
            (fields::voice_cancel_padding + theme::stroke) * 2.0f;

        button_style cancel_button;
        cancel_button.font_size = fields::small_button_size;
        cancel_button.alpha = opacity;

        if (engine::ui::button(frame, widget_key("voice-cancel"),

                               {footer.right() - cancel_width, footer.y,
                                cancel_width, footer.h},

                               cancel_text, cancel_button)) {
            begin_close(voices);
        }

        guard.reset();

        if (voices.confirm_fade <= 0.0f) {
            return;
        }

        const bool interactive = voices.confirm_open &&
                                 voices.confirm_fade >= 1.0f && settled(voices);

        const card_dialog_action action =
            draw_package_modal(frame, voices.confirm_fade, interactive,
                               i18n::tr(i18n::key::roomVoiceDeleteAllTitle),
                               i18n::tr(i18n::key::roomVoiceDeleteAllConfirm),
                               i18n::tr(i18n::key::commonDelete), true);

        if (!interactive) {
            return;
        }

        if (action == card_dialog_action::Confirm ||
            action == card_dialog_action::Cancel) {
            voices.confirm_open = false;
        }

        if (action == card_dialog_action::Confirm) {
            fields::remove_all(game, voices_of(state, screen));
        }
    });
}

} // namespace

} // namespace mano::game::ui
