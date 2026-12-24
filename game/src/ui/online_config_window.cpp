#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_dialog_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
namespace fields = online_config_fields;

struct online_config_window_local {

    static void open_voices(core::game &game, online_api_state &state,
                            const std::string &key, std::string_view screen);

    static void

    draw_voices_button(core::game &game, frame &frame, online_api_state &state,
                       const online_config_modal &modal, const rect &box,
                       float opacity, std::string_view screen);

    static bool finish_config(core::game &game, frame &frame,
                              online_api_state &state,
                              online_config_modal &online_config_modal,
                              online_config_dialog online_config_dialog,
                              dialog_action dialog_action);

    static fields::labels labels_of(online_api_state &state);

    static fields::form form_of(online_api_state &state,
                                online_config_dialog dialog);

    static rect voices_button_box(frame &frame, const rect &content, float top,
                                  float &model_trailing);

    static void take_key_focus(frame &frame, online_config_modal &modal,
                               fields::stage which);

    static dialog_action draw_form_and_footer(
        frame &frame, core::game &game, online_api_state &state,
        online_config_modal &modal, online_config_dialog dialog,
        const fields::labels &options, const fields::form &value,
        const rect &content, float top, float &model_trailing, float opacity,
        std::string_view screen);

    static void draw_popup(frame &frame, core::game &game,
                           online_api_state &state, online_config_dialog dialog,
                           std::string_view screen, float height, bool tts);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace fields = online_config_fields;
namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

fields::stage stage_of(online_config_dialog dialog) {
    if (dialog == online_config_dialog::Tts) {
        return fields::stage::Tts;
    }

    if (dialog == online_config_dialog::Mt) {
        return fields::stage::Mt;
    }

    return fields::stage::Bots;
}

fields::labels online_config_window_local::labels_of(online_api_state &state) {
    return {
        .language = &state.label_language,
        .tts_providers = &state.tts_provider_labels,
        .mt_providers = &state.mt_provider_labels,
        .bots_providers = &state.bots_provider_labels,
    };
}

fields::form online_config_window_local::form_of(online_api_state &state,
                                                 online_config_dialog dialog) {
    online_config_modal &modal =
        online_dialog_shared_helpers::config_modal(state, dialog);

    return {
        .provider_open = &modal.provider_open,
        .provider_index = &modal.provider_index,
        .model_open = &modal.model_open,
        .model_index = &modal.model_index,
        .key = &modal.key,
    };
}

rect online_config_window_local::voices_button_box(frame &frame,
                                                   const rect &content,
                                                   float top,
                                                   float &model_trailing) {
    const row_boxes model_row =
        split_row(content, top + row_gap + engine::ui::row_height);

    const std::string_view voices_text = i18n::tr(i18n::key::roomClonedVoices);

    const engine::ui::text_style style =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float width =
        frame.surfaces().text().measure(voices_text, style) +
        ((fields::voices_button_padding + theme::stroke) * 2.0F);

    model_trailing = width + fields::voices_button_gap;

    return {
        .x = model_row.control.right() - width,
        .y = model_row.control.y,
        .w = width,
        .h = engine::ui::row_height,
    };
}

void online_config_window_local::open_voices(core::game &game,
                                             online_api_state &state,
                                             const std::string &key,
                                             std::string_view screen) {
    online_voices_modal &modal = state.voices;

    modal.open = true;
    modal.closing = false;
    modal.fade = 0.0F;
    modal.confirm_open = false;
    modal.confirm_fade = 0.0F;
    ++modal.session;

    state.tts.provider_open = false;
    state.tts.model_open = false;
    state.mt.provider_open = false;
    state.mt.model_open = false;
    state.bots.provider_open = false;
    state.bots.model_open = false;

    game.lobby_ui().reload(
        online_dialog_shared_helpers::voices_of(state, screen), key);
}

/// @param dialog Borrowed online_config_dialog supplied by the caller.
/// @return The paired values computed by the call.
std::pair<engine::ui::widget_id, engine::ui::widget_id>
footer_keys(online_config_dialog dialog) {
    if (dialog == online_config_dialog::Mt) {
        return {
            widget_key("online-mt-confirm"),
            widget_key("online-mt-cancel"),
        };
    }

    if (dialog == online_config_dialog::Bots) {
        return {
            widget_key("online-bots-confirm"),
            widget_key("online-bots-cancel"),
        };
    }

    return {
        widget_key("online-tts-confirm"),
        widget_key("online-tts-cancel"),
    };
}

/// The cloned voices button, active once the configured key resolves.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param modal Modal state whose fade and result are advanced.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @param screen Borrowed UTF-8 text; must outlive the call.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void online_config_window_local::draw_voices_button(
    core::game &game, frame &frame, online_api_state &state,
    const online_config_modal &modal, const rect &box, float opacity,
    std::string_view screen) {
    button_style voices_style;
    voices_style.font_size = theme::small_size;
    voices_style.alpha = opacity;

    voices_style.disabled =
        engine::online::resolve_api_key(
            {
                .provider = engine::online::dashscope_provider_id,
                .key = modal.key,
            })
            .empty();

    if (frame.buttons().button(widget_key("online-voice-list"), box,
                               i18n::tr(i18n::key::roomClonedVoices),
                               voices_style)) {
        online_config_window_local::open_voices(game, state, modal.key, screen);
    }
}

/// Takes the key field's focus once the dialog settles without a held press.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param modal Modal state whose fade and result are advanced.
/// @param which Discriminator selecting the measured variant.
void online_config_window_local::take_key_focus(frame &frame,
                                                online_config_modal &modal,
                                                fields::stage which) {
    if (modal.focus_request && !frame.pointer().buttons().down) {
        frame.focus().set_focus_id(fields::key_id(which));
        modal.focus_request = false;
    }
}

/// Applies the dialog result: settings on confirm, then the fade close.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param modal Modal state whose fade and result are advanced.
/// @param dialog Borrowed online_config_dialog supplied by the caller.
/// @param action Dialog action returned by the modal for the caller to apply.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool online_config_window_local::finish_config(core::game &game, frame &frame,
                                               online_api_state &state,
                                               online_config_modal &modal,
                                               online_config_dialog dialog,
                                               dialog_action action) {
    const bool confirmed =
        action == dialog_action::Confirm ||
        (settled(modal) && !state.voices.open && enter_pressed(frame));

    const bool cancelled = action == dialog_action::Cancel;

    if (!confirmed && !cancelled) {
        return false;
    }

    if (confirmed) {
        if (dialog == online_config_dialog::Tts) {
            game.settings().online_tts_provider =
                std::string(fields::provider_id_at(fields::stage::Tts,
                                                   modal.provider_index));

            game.settings().online_tts_model = fields::model_id_at(
                fields::stage::Tts, {
                                        .provider = modal.provider_index,
                                        .model = modal.model_index,
                                    });

            game.settings().online_tts_key = modal.key;
        } else if (dialog == online_config_dialog::Mt) {
            game.settings().online_mt_provider =
                std::string(fields::provider_id_at(fields::stage::Mt,
                                                   modal.provider_index));

            game.settings().online_mt_model = fields::model_id_at(
                fields::stage::Mt, {
                                       .provider = modal.provider_index,
                                       .model = modal.model_index,
                                   });

            game.settings().online_mt_key = modal.key;
        } else {
            game.settings().bots_provider = std::string(fields::provider_id_at(
                fields::stage::Bots, modal.provider_index));

            game.settings().bots_model = fields::model_id_at(
                fields::stage::Bots, {
                                         .provider = modal.provider_index,
                                         .model = modal.model_index,
                                     });

            game.settings().bots_key = modal.key;
        }

        game.save_settings();
    }

    if (frame.focus().focus_id() == fields::key_id(stage_of(dialog))) {
        frame.focus().set_focus_id(0);
    }

    online_dialog_shared_helpers::begin_close_config(state, dialog);

    return true;
}
} // namespace

dialog_action online_config_window_local::draw_form_and_footer(
    frame &frame, core::game &game, online_api_state &state,
    online_config_modal &modal, online_config_dialog dialog,
    const fields::labels &options, const fields::form &value,
    const rect &content, float top, float &model_trailing, float opacity,
    std::string_view screen) {
    const fields::stage which = stage_of(dialog);

    const bool cloned_voices =
        dialog == online_config_dialog::Tts &&
        fields::provider_id_at(fields::stage::Tts, modal.provider_index) ==
            engine::online::dashscope_provider_id;

    rect voices_box;

    if (cloned_voices) {
        voices_box = voices_button_box(frame, content, top, model_trailing);
    }

    const fields::form_draw drawn =
        fields::online_config_fields_helpers::draw_form(
            frame, options, which, value, content, top,
            fields::trailing_space{model_trailing}, opacity);

    dialog_action action = dialog_action::None;

    // The dropdown panels an expanded row draws last can reach over the
    // cloned voice button and the footer, so those controls must not see
    // the click that picks an option.
    {
        panel_block panels(frame);

        const std::vector<std::string> &providers =
            fields::providers_of(options, which);

        panels.cover((*value.provider_open), drawn.provider_box,
                     providers.size());

        const std::size_t model_count =
            fields::model_ids(which, modal.provider_index).size();

        panels.cover((*value.model_open), drawn.model_box, model_count);

        if (cloned_voices) {
            draw_voices_button(game, frame, state, modal, voices_box, opacity,
                               screen);
        }

        take_key_focus(frame, modal, which);

        const rect footer{
            .x = content.x,
            .y = drawn.bottom + fields::footer_gap,
            .w = content.w,
            .h = theme::modal_footer_height,
        };

        const auto [confirm_id, cancel_id] = footer_keys(dialog);

        action = form_helpers::dialog_footer(
            frame, footer,
            {
                .confirm = i18n::tr(i18n::key::commonOk),
                .cancel = i18n::tr(i18n::key::commonCancel),
            },
            {
                .confirm_primary = false,
                .confirm_enabled = true,
                .opacity = opacity,
            },
            confirm_id, cancel_id);
    }

    return action;
}

void online_config_window_local::draw_popup(frame &frame, core::game &game,
                                            online_api_state &state,
                                            online_config_dialog dialog,
                                            std::string_view screen,
                                            float height, bool tts) {
    online_config_modal &modal =
        online_dialog_shared_helpers::config_modal(state, dialog);

    if (!modal.open) {
        return;
    }

    const fields::stage which = stage_of(dialog);
    const float opacity = engine::ui::modal_alpha(modal.fade);

    const dialog_window shell{frame,
                              {
                                  .width = fields::panel_width,
                                  .height = height,
                                  .margin = modal_margin,
                              },
                              i18n::tr(tts ? i18n::key::roomConfigureOnlineTts
                                           : i18n::key::roomConfigureOnlineApi),
                              opacity,
                              settled(modal) && !state.voices.open};

    const rect content = shell.content();
    fields::sync_labels(labels_of(state));
    const fields::labels options = labels_of(state);
    const float top = content.y + row_gap;
    const fields::form value = form_of(state, dialog);
    float model_trailing = 0.0F;

    const dialog_action action =
        draw_form_and_footer(frame, game, state, modal, dialog, options, value,
                             content, top, model_trailing, opacity, screen);

    if (finish_config(game, frame, state, modal, dialog, action)) {
        return;
    }

    if (!state.voices.open) {
        fields::online_config_fields_helpers::draw_panels(
            frame, options, which, value, content, top,
            fields::trailing_space{model_trailing}, opacity);
    }
}

void online_dialog_shared_helpers::draw_config_window(
    frame &frame, core::game &game, online_api_state &state,
    online_config_dialog dialog, std::string_view screen) {
    const float height = dialog_content_top + row_gap + fields::form_height +
                         fields::footer_gap + theme::modal_footer_height +
                         dialog_padding + theme::stroke;

    const bool tts = dialog == online_config_dialog::Tts;

    frame.deferred().queue_popup(
        [&frame, &game, &state, dialog, height, tts, screen] {
            online_config_window_local::draw_popup(frame, game, state, dialog,
                                                   screen, height, tts);
        });
}
} // namespace manotete::game::ui
