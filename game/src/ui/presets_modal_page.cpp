#include "manotete/game/ui/presets_modal_page.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_presets_modal_helpers.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::text_style;
using engine::ui::widget_key;
} // namespace

void presets_modal_page::clamp_preset_index(data::character &entry,
                                            character_state &view) {
    const std::size_t count = entry.presets.size();

    if (count == 0) {
        view.preset_index = 0;
    } else if (view.preset_index >= count) {
        view.preset_index = count - 1;
    }
}

presets_modal_page::presets_modal_metrics
presets_modal_page::measure_modal(frame &frame, float ceiling) {
    text_style body_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float line = frame.surfaces().text().line_height(body_style);

    text_style wrap_style = body_style;
    wrap_style.wrap = true;
    const float wrapped_line = frame.surfaces().text().line_height(wrap_style);
    const float wrap_gap = std::max(0.0F, wrap_style.line_gap);

    const float default_speech =
        (2.0F * engine::ui::text_box_padding_y) +
        (static_cast<float>(presets_modal_page::presets_speech_lines) *
         wrapped_line) +
        (static_cast<float>(presets_modal_page::presets_speech_lines - 1) *
         wrap_gap);

    const float min_speech =
        (2.0F * engine::ui::text_box_padding_y) +
        (static_cast<float>(presets_modal_page::presets_speech_min_lines) *
         wrapped_line) +
        (static_cast<float>(presets_modal_page::presets_speech_min_lines - 1) *
         wrap_gap);

    const float fixed_body = engine::ui::row_height + caption_gap + line +
                             field_gap + voice_gap + engine::ui::row_height;

    float wanted = dialog_content_top + presets_modal_page::presets_body_gap +
                   fixed_body + default_speech + message_gap + line +
                   message_gap + engine::ui::theme::modal_footer_height +
                   dialog_padding + engine::ui::theme::stroke;

    if (wanted > ceiling) {
        const float shrink =
            std::min(wanted - ceiling, default_speech - min_speech);

        wanted -= shrink;
    }

    return {
        .line = line,
        .height = std::min(wanted, ceiling),
        .detail_min = fixed_body,
    };
}

void presets_modal_page::draw_body(core::game &game, frame &frame,
                                   data::character &entry,
                                   character_state &view, const rect &content,
                                   float body_top, float body_bottom,
                                   float alpha, bool ready, bool detail_room) {
    const float list_width = content.w * presets_modal_page::presets_list_share;

    const rect list_area{
        .x = content.x,
        .y = body_top,
        .w = list_width,
        .h = std::max(0.0F, body_bottom - body_top),
    };

    const rect pane{
        .x = content.x + list_width + presets_modal_page::presets_column_gap,
        .y = body_top,
        .w = std::max(0.0F, content.w - list_width -
                                presets_modal_page::presets_column_gap),
        .h = std::max(0.0F, body_bottom - body_top),
    };

    if (const std::optional<std::size_t> picked =
            game.editors_ui().draw_preset_names(frame, entry, view, list_area,
                                                body_bottom, ready, alpha)) {
        if (*picked != view.preset_index) {
            // Editors keep the caret and the scroll of the preset that was
            // open, not of the one the player just selected.
            character_edit_presets_modal_helpers::reset_preset_editors(frame);
        }

        view.preset_index = *picked;
        game.character_editor().presets_message.at(0) = '\0';
    }

    presets_modal_page::clamp_preset_index(entry, view);
    game.editors_ui().sync_preset_preview(entry, view, ready);

    if (!entry.presets.empty() && pane.w > 0.0F && detail_room) {
        game.editors_ui().draw_preset_detail(frame, entry, view, pane,
                                             body_bottom, ready, alpha);
    }
}

void presets_modal_page::draw_footer(
    core::game &game, frame &frame, std::string_view message,
    const rect &content, const presets_modal_page::preset_footer_place &place,
    float alpha, bool ready) {
    if (!message.empty()) {
        screen_helpers::label(frame,
                              {
                                  .x = content.x,
                                  .y = place.message_top,
                                  .w = content.w,
                                  .h = place.line,
                              },
                              message, engine::ui::theme::body_size,
                              engine::ui::theme::error.scaled_alpha(alpha));
    }

    const dialog_action action = form_helpers::dialog_footer(
        frame,
        {
            .x = content.x,
            .y = place.top,
            .w = content.w,
            .h = engine::ui::theme::modal_footer_height,
        },
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonConfirm),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = true, .confirm_enabled = true, .opacity = alpha},
        widget_key("presets-dialog-confirm"),
        widget_key("presets-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (action == dialog_action::Confirm) {
        game.editors_ui().confirm_presets_modal();
    } else if (form_helpers::dialog_cancelled(
                   frame, action == dialog_action::Cancel)) {
        game.editors_ui().close_presets_modal();
    }
}
} // namespace manotete::game::ui
