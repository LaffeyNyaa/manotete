#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

constexpr float term_row_gap = 8.0F;
constexpr float terms_panel_width = 640.0F;
constexpr float side_button_extra = 8.0F;

/// The widths and fade of one term row, bundled because three adjacent floats
/// can silently trade places at a call site.
struct term_row_metrics {
    float input_width;
    float delete_width;
    float alpha;
};

/// Draws one term row: the hover band, its source and target fields and the
/// delete button; returns whether the delete was pressed.
bool draw_term_row(frame_state &frame, data::character &entry,
                   std::size_t index, const rect &row,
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
        frame.draw->fill(row, engine::ui::theme::control_hover.scaled_alpha(
                                  metrics.alpha * band.hover));
    }

    engine::ui::text_input(
        frame, widget_key("term-source", index),
        {.x = row.x, .y = row.y, .w = metrics.input_width, .h = row.h},
        entry.terms.at(index).source, 0, false, metrics.alpha);

    engine::ui::text_input(frame, widget_key("term-target", index),
                           {
                               .x = row.x + metrics.input_width + body_gap,
                               .y = row.y,
                               .w = metrics.input_width,
                               .h = row.h,
                           },
                           entry.terms.at(index).target, 0, false,
                           metrics.alpha);

    const rect remove_box{
        .x = row.x + ((metrics.input_width + body_gap) * 2.0F),
        .y = row.y,
        .w = metrics.delete_width,
        .h = row.h,
    };

    return engine::ui::button(frame, widget_key("term-delete", index),
                              remove_box,
                              engine::i18n::tr(engine::i18n::key::commonDelete),
                              {.danger = true, .alpha = metrics.alpha});
}
} // namespace

void draw_terms_modal(core::state &game, frame_state &frame, float opacity,
                      bool interactive) {
    data::character *entry = editor::current_character(game);

    if (entry == nullptr) {
        return;
    }

    const std::size_t count = entry->terms.size();
    const bool empty = count == 0;
    const bool at_capacity = count >= data::term_capacity;
    const bool has_notice = empty || at_capacity;

    const float line = frame.text->line_height(engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary));

    const float notice_height = has_notice ? term_row_gap + line : 0.0F;

    const float header_row_height = engine::ui::row_height;
    const float row_pitch = term_row_gap + engine::ui::row_height;
    const float rows_height = static_cast<float>(count) * row_pitch;

    const float fixed_body = header_row_height + notice_height + message_gap +
                             engine::ui::theme::modal_footer_height;

    const float max_list_height = std::max(
        0.0F, static_cast<float>(frame.dp_height) - (page_padding_y * 2.0F) -
                  dialog_content_top - dialog_padding -
                  engine::ui::theme::stroke - fixed_body);

    const float list_height = std::min(rows_height, max_list_height);

    const float height = dialog_content_top + fixed_body + list_height +
                         dialog_padding + engine::ui::theme::stroke;

    const dialog_window shell(frame,
                              {
                                  .width = terms_panel_width,
                                  .height = height,
                                  .margin = page_padding_y,
                              },
                              engine::i18n::tr(engine::i18n::key::termsTitle),
                              opacity, interactive && opacity >= 1.0F);

    const float alpha = shell.alpha();
    const rect content = shell.content();
    const bool ready = shell.ready();

    const rect list_box{
        .x = content.x,
        .y = content.y + header_row_height,
        .w = content.w,
        .h = list_height,
    };

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonAdd)) +
        side_button_extra;

    engine::ui::button_style add_style;
    add_style.alpha = alpha;
    add_style.disabled = at_capacity;

    const rect add_box{
        .x = content.right() - add_width,
        .y = content.y,
        .w = add_width,
        .h = header_row_height,
    };

    if (engine::ui::button(frame, widget_key("terms-add"), add_box,
                           engine::i18n::tr(engine::i18n::key::commonAdd),
                           add_style)) {
        entry->term_add();
    }

    const float delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        side_button_extra;

    const float row_width =
        engine::ui::widget_detail::scroll_content_width(list_box, rows_height);

    const float input_width =
        (row_width - delete_width - (body_gap * 2.0F)) * 0.5F;

    label(frame,
          {
              .x = content.x,
              .y = content.y,
              .w = input_width,
              .h = header_row_height,
          },
          engine::i18n::tr(engine::i18n::key::termsSource),
          engine::ui::theme::small_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    label(frame,
          {
              .x = content.x + input_width + body_gap,
              .y = content.y,
              .w = input_width,
              .h = header_row_height,
          },
          engine::i18n::tr(engine::i18n::key::termsTarget),
          engine::ui::theme::small_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    const bool scrollable = rows_height > list_height;

    if (scrollable && !game.character_editor.terms_modal_open) {
        // A closed window keeps the scroll offset at its top, so the next term
        // list opens at the first row instead of somewhere mid-list.
        engine::ui::scroll_reset(frame, widget_key("terms-scroll"));
    }

    float offset = 0.0F;

    if (count > 0) {
        offset = engine::ui::scroll_area(frame, widget_key("terms-scroll"),
                                         list_box, rows_height);
    }

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = list_box.x,
            .y = list_box.y + term_row_gap +
                 (static_cast<float>(index) * row_pitch) - offset,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        if (draw_term_row(frame, *entry, index, row,
                          {
                              .input_width = input_width,
                              .delete_width = delete_width,
                              .alpha = alpha,
                          })) {
            entry->term_remove(index);
            break;
        }
    }

    if (count > 0) {
        engine::ui::scroll_area_end(
            frame, widget_key("terms-scroll"), list_box,
            {.content_height = rows_height, .offset = offset}, alpha);
    }

    if (has_notice) {
        const rect notice{
            .x = content.x,
            .y = list_box.bottom() + term_row_gap,
            .w = content.w,
            .h = line,
        };

        label(frame, notice,
              engine::i18n::tr(empty ? engine::i18n::key::termsEmpty
                                     : engine::i18n::key::termsLimit),
              engine::ui::theme::body_size,
              engine::ui::theme::secondary.scaled_alpha(alpha));
    }

    const float footer_top = list_box.bottom() + notice_height + message_gap;

    const dialog_action action = dialog_footer(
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

    if (dialog_confirmed(frame, action == dialog_action::Confirm)) {
        confirm_terms_modal(game);
    } else if (dialog_cancelled(frame, action == dialog_action::Cancel)) {
        close_terms_modal(game);
    }
}

void close_terms_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = editor::current_character(game)) {
        entry->terms = editor.terms_snapshot;
        std::ignore = game.data->character_save(*entry);
    }

    editor.terms_modal_open = false;
}

void confirm_terms_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = editor::current_character(game)) {
        std::ignore = game.data->character_save(*entry);
    }

    editor.terms_modal_open = false;
}
} // namespace manotete::game::ui
