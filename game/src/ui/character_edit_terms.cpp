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
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float term_row_gap = 8.0f;
constexpr float terms_panel_width = 640.0f;
constexpr float scrollbar_width = engine::ui::widget_detail::scrollbar_width;
constexpr float side_button_extra = 8.0f;
constexpr float hover_speed = 8.0f;
constexpr float press_speed = 14.0f;
constexpr int label_size = 16;

const color delete_background = engine::ui::rgb(0xA61C28);
const color delete_active = engine::ui::rgb(0x5E0A10);

/** Draws a button with the red danger face of the delete controls, faded with
    the modal around it. */
bool danger_button(frame_state &frame, widget_id id, const rect &box,
                   std::string_view label_text, float opacity) {
    widget_state &state = frame.state(id);
    const bool hot = frame.hot(box);

    frame.approach(state.hover, engine::ui::glide{
                                    .target = hot ? 1.0f : 0.0f,
                                    .speed = hover_speed,
                                });

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, engine::ui::glide{
                                    .target = held ? 1.0f : 0.0f,
                                    .speed = press_speed,
                                });

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const color face =
        engine::ui::mix(engine::ui::mix(delete_background,
                                        engine::ui::theme::accent, state.hover),
                        delete_active, state.press);

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);

    frame.draw->stroke(box, engine::ui::theme::accent_deep.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::body_text, text_align::Center, box.h);

    style.tint = style.tint.scaled_alpha(alpha);

    frame.text->draw(*frame.draw, label_text, box, style);

    bool pressed = false;

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        pressed = frame.hot(box);
    }

    return pressed;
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

    const float line = frame.text->line_height(
        engine::ui::make_text_style(18, engine::ui::theme::secondary));

    const float notice_height = has_notice ? term_row_gap + line : 0.0f;

    const float header_row_height = engine::ui::row_height;
    const float row_pitch = term_row_gap + engine::ui::row_height;
    const float rows_height = static_cast<float>(count) * row_pitch;

    const float fixed_body = header_row_height + notice_height + message_gap +
                             engine::ui::theme::modal_footer_height;

    const float max_list_height = std::max(
        0.0f, static_cast<float>(frame.dp_height) - (page_padding_y * 2.0f) -
                  dialog_content_top - dialog_padding -
                  engine::ui::theme::stroke - fixed_body);

    const float list_height = std::min(rows_height, max_list_height);

    const float height = dialog_content_top + fixed_body + list_height +
                         dialog_padding + engine::ui::theme::stroke;

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0f;

    const auto dp_width = static_cast<float>(frame.dp_width);
    const auto dp_height = static_cast<float>(frame.dp_height);

    const rect box{
        .x = (dp_width - terms_panel_width) * 0.5f,
        .y = (dp_height - height) * 0.5f,
        .w = terms_panel_width,
        .h = height,
    };

    const engine::ui::modal_scope guard{frame, alpha, !ready};

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::termsTitle), alpha);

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

    const float row_width = content.w - scrollbar_width;

    const float input_width =
        (row_width - delete_width - (body_gap * 2.0f)) * 0.5f;

    label(frame,
          {
              .x = content.x,
              .y = content.y,
              .w = input_width,
              .h = header_row_height,
          },
          engine::i18n::tr(engine::i18n::key::termsSource), label_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    label(frame,
          {
              .x = content.x + input_width + body_gap,
              .y = content.y,
              .w = input_width,
              .h = header_row_height,
          },
          engine::i18n::tr(engine::i18n::key::termsTarget), label_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    const rect list_box{
        .x = content.x,
        .y = content.y + header_row_height,
        .w = content.w,
        .h = list_height,
    };

    const bool scrollable = rows_height > list_height;

    if (scrollable) {
        // Rows hidden by the clip keep their hit boxes, so presses on the
        // labels above and the notice below must be claimed before the rows.
        engine::ui::pressable(frame, widget_key("terms-list-top"),
                              {
                                  .x = content.x,
                                  .y = content.y,
                                  .w = content.w,
                                  .h = header_row_height,
                              },
                              frame.state(widget_key("terms-list-top")), true);

        engine::ui::pressable(frame, widget_key("terms-list-bottom"),
                              {
                                  .x = content.x,
                                  .y = list_box.bottom(),
                                  .w = content.w,
                                  .h = notice_height + message_gap,
                              },
                              frame.state(widget_key("terms-list-bottom")),
                              true);

        // A closed window keeps the scroll offset at its top, so the next term
        // list opens at the first row instead of somewhere mid-list.
        if (!game.character_editor.terms_modal_open) {
            widget_state &scroll = frame.state(widget_key("terms-scroll"));

            scroll.scroll = 0.0f;
            scroll.scroll_shown = 0.0f;
        }
    }

    float offset = 0.0f;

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

        if (frame.hot(row)) {
            frame.draw->fill(
                row, engine::ui::theme::control_hover.scaled_alpha(alpha));
        }

        engine::ui::text_input(
            frame, widget_key("term-source", index),
            {.x = row.x, .y = row.y, .w = input_width, .h = row.h},
            entry->terms.at(index).source, 0, false, alpha);

        engine::ui::text_input(frame, widget_key("term-target", index),
                               {
                                   .x = row.x + input_width + body_gap,
                                   .y = row.y,
                                   .w = input_width,
                                   .h = row.h,
                               },
                               entry->terms.at(index).target, 0, false, alpha);

        const rect remove_box{
            .x = row.x + ((input_width + body_gap) * 2.0f),
            .y = row.y,
            .w = delete_width,
            .h = row.h,
        };

        if (danger_button(frame, widget_key("term-delete", index), remove_box,
                          engine::i18n::tr(engine::i18n::key::commonDelete),
                          alpha)) {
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
              18, engine::ui::theme::secondary.scaled_alpha(alpha));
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
