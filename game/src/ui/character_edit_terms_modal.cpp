#include "manotete/game/ui/character_edit_terms_modal.h"

#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::widget_key;

constexpr float term_row_gap = 8.0F;
constexpr float side_button_extra = 8.0F;
} // namespace

terms_layout character_edit_terms_modal::measure(const frame &frame,
                                                 std::size_t count) {
    terms_layout metrics;
    metrics.empty = count == 0;
    metrics.has_notice = metrics.empty || count >= data::term_capacity;

    metrics.line =
        frame.surfaces().text().line_height(engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary));

    metrics.notice_height =
        metrics.has_notice ? term_row_gap + metrics.line : 0.0F;

    metrics.header_row_height = engine::ui::row_height;
    metrics.row_pitch = term_row_gap + engine::ui::row_height;
    metrics.rows_height = static_cast<float>(count) * metrics.row_pitch;

    const float fixed_body = metrics.header_row_height + metrics.notice_height +
                             message_gap +
                             engine::ui::theme::modal_footer_height;

    metrics.list = list_layout({
        .viewport_height = static_cast<float>(frame.metrics().dp_height()),
        .margin = page_padding_y,
        .dialog_overhead =
            dialog_content_top + dialog_padding + engine::ui::theme::stroke,
        .fixed_body = fixed_body,
        .rows_height = metrics.rows_height,
        .header_height = metrics.header_row_height,
        .footer_gap = metrics.notice_height + message_gap,
    });

    metrics.add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonAdd)) +
        side_button_extra;

    metrics.delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        side_button_extra;

    return metrics;
}

void character_edit_terms_modal::draw_header(frame &frame, const rect &content,
                                             const terms_layout &metrics,
                                             float alpha, bool at_capacity,
                                             data::character &entry) {
    const rect list_box{
        .x = content.x,
        .y = content.y + metrics.list.list_y,
        .w = content.w,
        .h = metrics.list.list_height,
    };

    const float row_width = engine::ui::widget_detail::scroll_content_width(
        list_box, metrics.rows_height);

    const float input_width =
        (row_width - metrics.delete_width - (body_gap * 2.0F)) * 0.5F;

    engine::ui::button_style add_style;
    add_style.alpha = alpha;
    add_style.disabled = at_capacity;

    const rect add_box{
        .x = content.right() - metrics.add_width,
        .y = content.y,
        .w = metrics.add_width,
        .h = metrics.header_row_height,
    };

    if (frame.buttons().button(widget_key("terms-add"), add_box,
                               engine::i18n::tr(engine::i18n::key::commonAdd),
                               add_style)) {
        entry.term_add();
    }

    screen_helpers::label(frame,
                          {
                              .x = content.x,
                              .y = content.y,
                              .w = input_width,
                              .h = metrics.header_row_height,
                          },
                          engine::i18n::tr(engine::i18n::key::termsSource),
                          engine::ui::theme::small_size,
                          engine::ui::theme::secondary.scaled_alpha(alpha));

    screen_helpers::label(frame,
                          {
                              .x = content.x + input_width + body_gap,
                              .y = content.y,
                              .w = input_width,
                              .h = metrics.header_row_height,
                          },
                          engine::i18n::tr(engine::i18n::key::termsTarget),
                          engine::ui::theme::small_size,
                          engine::ui::theme::secondary.scaled_alpha(alpha));
}

void character_edit_terms_modal::draw_rows(frame &frame, core::game &game,
                                           data::character &entry,
                                           const rect &list_box,
                                           const terms_layout &metrics,
                                           float alpha) {
    const std::size_t count = entry.terms.size();

    if (metrics.rows_height > metrics.list.list_height &&
        !game.character_editor().terms_modal_open) {
        // A closed window keeps the scroll offset at its top, so the next term
        // list opens at the first row instead of somewhere mid-list.
        frame.scrolling().scroll_reset(widget_key("terms-scroll"));
    }

    float offset = 0.0F;

    if (count > 0) {
        offset = frame.scrolling().scroll_area(widget_key("terms-scroll"),
                                               list_box, metrics.rows_height);
    }

    const float row_width = engine::ui::widget_detail::scroll_content_width(
        list_box, metrics.rows_height);

    const float input_width =
        (row_width - metrics.delete_width - (body_gap * 2.0F)) * 0.5F;

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = list_box.x,
            .y = list_box.y + term_row_gap +
                 (static_cast<float>(index) * metrics.row_pitch) - offset,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        if (draw_term_row(frame, entry, index, row,
                          {
                              .input_width = input_width,
                              .delete_width = metrics.delete_width,
                              .alpha = alpha,
                          })) {
            entry.term_remove(index);
            break;
        }
    }

    if (count > 0) {
        frame.scrolling().scroll_area_end(
            widget_key("terms-scroll"), list_box,
            {.content_height = metrics.rows_height, .offset = offset}, alpha);
    }
}

void character_edit_terms_modal::draw_notice(frame &frame, const rect &list_box,
                                             const terms_layout &metrics,
                                             float alpha) {
    if (!metrics.has_notice) {
        return;
    }

    const rect notice{
        .x = list_box.x,
        .y = list_box.bottom() + term_row_gap,
        .w = list_box.w,
        .h = metrics.line,
    };

    screen_helpers::label(frame, notice,
                          engine::i18n::tr(metrics.empty
                                               ? engine::i18n::key::termsEmpty
                                               : engine::i18n::key::termsLimit),
                          engine::ui::theme::body_size,
                          engine::ui::theme::secondary.scaled_alpha(alpha));
}

void character_edit_terms_modal::draw_footer(frame &frame, core::game &game,
                                             const rect &content,
                                             const modal_list_layout &layout,
                                             float alpha, bool ready) {
    const float footer_top = content.y + layout.footer_top;

    const dialog_action action = form_helpers::dialog_footer(
        frame,
        {
            .x = content.x,
            .y = footer_top,
            .w = content.w,
            .h = engine::ui::theme::modal_footer_height,
        },
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = false, .confirm_enabled = true, .opacity = alpha},
        widget_key("character-dialog-confirm"),
        widget_key("character-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (form_helpers::dialog_confirmed(frame,
                                       action == dialog_action::Confirm)) {
        game.editors_ui().confirm_terms_modal();
    } else if (form_helpers::dialog_cancelled(
                   frame, action == dialog_action::Cancel)) {
        game.editors_ui().close_terms_modal();
    }
}

bool character_edit_terms_modal::draw_term_row(
    frame &frame, data::character &entry, std::size_t index, const rect &row,
    const term_row_metrics &metrics) {
    // The row band is no widget of its own, so its hover eases on a state
    // slot keyed by the row, the way every lit band in the game does.
    engine::ui::widget_state &band = frame.state(widget_key("term-row", index));

    frame.approach(band.hover,
                   engine::ui::glide{
                       .target = frame.hot(row) ? 1.0F : 0.0F,
                       .speed = engine::ui::widget_detail::hover_speed,
                   });

    if (band.hover > 0.004F) {
        frame.surfaces().draw().fill(
            row, engine::ui::theme::control_hover.scaled_alpha(metrics.alpha *
                                                               band.hover));
    }

    frame.text_fields().text_input(
        widget_key("term-source", index),
        {.x = row.x, .y = row.y, .w = metrics.input_width, .h = row.h},
        entry.terms.at(index).source, 0, false, metrics.alpha);

    frame.text_fields().text_input(
        widget_key("term-target", index),
        {
            .x = row.x + metrics.input_width + body_gap,
            .y = row.y,
            .w = metrics.input_width,
            .h = row.h,
        },
        entry.terms.at(index).target, 0, false, metrics.alpha);

    const rect remove_box{
        .x = row.x + ((metrics.input_width + body_gap) * 2.0F),
        .y = row.y,
        .w = metrics.delete_width,
        .h = row.h,
    };

    return frame.buttons().button(
        widget_key("term-delete", index), remove_box,
        engine::i18n::tr(engine::i18n::key::commonDelete),
        {.danger = true, .alpha = metrics.alpha});
}
} // namespace manotete::game::ui::detail
