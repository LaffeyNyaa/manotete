#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_dialog_shared.h"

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

/// Whether the delete-all button may be pressed, so its disabled look and its
/// click share one rule.
/// @param value Value read from the parsed structure without taking ownership.
/// @return True when the operation succeeded; false on refusal or failure.
bool delete_all_enabled(const fields::voices &value) {
    return !fields::busy(value) && !value.ids->empty();
}

/// The list height and fade of the voices panel, bundled so the two adjacent
/// floats cannot trade places at a call site.
struct voice_list_layout {
    float list_height;
    float opacity;
};

/// The outer height and inner list height of the voices popup, bundled so the
/// two adjacent floats cannot trade places at a call site.
struct voice_popup_size {
    float height;
    float list_height;
};

/// The confirmation modal of deleting every cloned voice, drawn above the
/// voice list once its own fade has begun.
struct online_voices_window_local {
    static void draw_delete_all_button(frame &frame,
                                       online_voices_modal &voices,
                                       const fields::voices &voice_fields,
                                       const rect &content, float opacity);

    static rect draw_list(frame &frame, core::game &game,
                          const fields::voices &voice_fields,
                          const rect &content, const voice_list_layout &layout,
                          std::string_view screen);

    static void draw_cancel_button(frame &frame, online_voices_modal &voices,
                                   const rect &footer, float opacity);

    static void draw_popup(frame &frame, core::game &game,
                           online_api_state &state, std::string_view screen,
                           const voice_popup_size &size);

    static void draw_delete_all_confirm(frame &frame, core::game &game,
                                        online_api_state &state,
                                        std::string_view screen,
                                        online_voices_modal &voices);
};

void online_voices_window_local::draw_delete_all_button(
    frame &frame, online_voices_modal &voices,
    const fields::voices &voice_fields, const rect &content, float opacity) {
    const std::string_view delete_all_text =
        i18n::tr(i18n::key::roomVoiceDeleteAll);

    const engine::ui::text_style delete_all_style =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, dialog_title_height);

    const float delete_all_width =
        frame.surfaces().text().measure(delete_all_text, delete_all_style) +
        ((fields::voice_delete_padding + theme::stroke) * 2.0F);

    button_style delete_all_button;
    delete_all_button.danger = true;
    delete_all_button.font_size = theme::small_size;
    delete_all_button.disabled = !delete_all_enabled(voice_fields);
    delete_all_button.alpha = opacity;

    const float title_y =
        content.y - dialog_title_height - dialog_title_padding - theme::stroke;

    if (frame.buttons().button(widget_key("roomVoiceDeleteAll"),
                               {
                                   .x = content.right() - delete_all_width,
                                   .y = title_y,
                                   .w = delete_all_width,
                                   .h = dialog_title_height,
                               },
                               delete_all_text, delete_all_button)) {
        voices.confirm_open = true;
    }
}

rect online_voices_window_local::draw_list(frame &frame, core::game &game,
                                           const fields::voices &voice_fields,
                                           const rect &content,
                                           const voice_list_layout &layout,
                                           std::string_view screen) {
    // A clamped panel leaves less room between its header and footer, so
    // the list yields to whatever band survives instead of pushing the
    // footer off the panel; the rows scroll inside it either way.
    const float available = std::max(fields::voice_empty_height,
                                     content.bottom() - fields::footer_gap -
                                         theme::modal_footer_height -
                                         (content.y + fields::voice_list_gap));

    const rect list_box{
        .x = content.x,
        .y = content.y + fields::voice_list_gap,
        .w = content.w,
        .h = std::min(layout.list_height, available),
    };

    const bool new_game = screen == online_api_dialog::new_game_voices_screen;

    fields::online_config_fields_helpers::draw_voice_list(
        frame, game, voice_fields,
        {
            .scroll = new_game ? "new-voice-rows" : "script-voice-rows",
            .remove = new_game ? "new-voice-delete" : "script-voice-delete",
        },
        list_box, layout.opacity);

    return list_box;
}

void online_voices_window_local::draw_cancel_button(frame &frame,
                                                    online_voices_modal &voices,
                                                    const rect &footer,
                                                    float opacity) {
    const std::string_view cancel_text = i18n::tr(i18n::key::commonCancel);

    const engine::ui::text_style cancel_style = engine::ui::make_text_style(
        theme::small_size, theme::body_text, text_align::Center,
        theme::modal_footer_height);

    const float cancel_width =
        frame.surfaces().text().measure(cancel_text, cancel_style) +
        ((fields::voice_cancel_padding + theme::stroke) * 2.0F);

    button_style cancel_button;
    cancel_button.font_size = theme::small_size;
    cancel_button.alpha = opacity;

    if (frame.buttons().button(widget_key("voice-cancel"),
                               {
                                   .x = footer.right() - cancel_width,
                                   .y = footer.y,
                                   .w = cancel_width,
                                   .h = footer.h,
                               },
                               cancel_text, cancel_button)) {
        online_dialog_shared_helpers::begin_close(voices);
    }
}

void online_voices_window_local::draw_popup(frame &frame, core::game &game,
                                            online_api_state &state,
                                            std::string_view screen,
                                            const voice_popup_size &size) {
    online_voices_modal &voices = state.voices;

    if (voices.fade <= 0.0F) {
        return;
    }

    const fields::voices voice_fields =
        online_dialog_shared_helpers::voices_of(state, screen);

    const bool confirm_active =
        voices.confirm_open || voices.confirm_fade > 0.0F;

    std::optional<dialog_window> shell;

    shell.emplace(frame,
                  dialog_shape{
                      .width = fields::voice_panel_width,
                      .height = size.height,
                      .margin = modal_margin,
                  },
                  i18n::tr(i18n::key::roomClonedVoices), voices.fade,
                  settled(voices) && !confirm_active);

    const float opacity = shell->alpha();
    const rect content = shell->content();
    draw_delete_all_button(frame, voices, voice_fields, content, opacity);

    const rect list_box = draw_list(
        frame, game, voice_fields, content,
        {.list_height = size.list_height, .opacity = opacity}, screen);

    const rect footer{
        .x = content.x,
        .y = list_box.bottom() + fields::footer_gap,
        .w = content.w,
        .h = theme::modal_footer_height,
    };

    draw_cancel_button(frame, voices, footer, opacity);
    shell.reset();
    draw_delete_all_confirm(frame, game, state, screen, voices);
}

void online_voices_window_local::draw_delete_all_confirm(
    frame &frame, core::game &game, online_api_state &state,
    std::string_view screen, online_voices_modal &voices) {
    if (voices.confirm_fade <= 0.0F) {
        return;
    }

    const bool interactive =
        voices.confirm_open && voices.confirm_fade >= 1.0F && settled(voices);

    const card_dialog_action action = cards_helpers::draw_package_modal(
        frame, voices.confirm_fade, interactive,
        i18n::tr(i18n::key::roomVoiceDeleteAllTitle),
        i18n::tr(i18n::key::roomVoiceDeleteAllConfirm),
        i18n::tr(i18n::key::commonDelete), true, true);

    if (!interactive) {
        return;
    }

    if (action == card_dialog_action::Confirm ||
        action == card_dialog_action::Cancel) {
        voices.confirm_open = false;
    }

    if (action == card_dialog_action::Confirm) {
        game.lobby_ui().remove_all(
            online_dialog_shared_helpers::voices_of(state, screen));
    }
}
} // namespace

void online_dialog_shared_helpers::draw_voices_window(frame &frame,
                                                      core::game &game,
                                                      online_api_state &state,
                                                      std::string_view screen) {
    online_voices_modal &modal = state.voices;

    const fields::voices value =
        online_dialog_shared_helpers::voices_of(state, screen);

    const bool fetching = fields::fetching(value);
    const std::size_t rows = modal.ids.size();
    const float rows_height = fields::list_height(rows);

    const float list_height =
        rows == 0 || fetching ? fields::voice_empty_height
                              : std::min(fields::voice_list_max, rows_height);

    const float height = dialog_content_top + fields::voice_list_gap +
                         list_height + fields::footer_gap +
                         theme::modal_footer_height + dialog_padding +
                         theme::stroke;

    frame.deferred().queue_popup(
        [&frame, &game, &state, height, list_height, screen] {
            online_voices_window_local::draw_popup(
                frame, game, state, screen,
                {.height = height, .list_height = list_height});
        });
}
} // namespace manotete::game::ui
