#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float list_row_gap = 4.0f;
constexpr float list_inset = 8.0f;
constexpr float scrollbar_width = engine::ui::widget_detail::scrollbar_width;
constexpr float row_pitch = engine::ui::row_height + list_row_gap;
constexpr float list_gap = 10.0f;
constexpr float list_padding = 6.0f;

/** The add and delete buttons that flank the name list; returns the box the
    delete button took, since the list frame ends one gap above it. */
rect draw_preset_list_buttons(core::state &game, frame_state &frame,
                              data::character &entry, character_state &view,
                              const rect &content, float body_bottom,
                              bool ready, float alpha) {
    core::character_editor_state &editor = game.character_editor;
    const std::size_t count = entry.presets.size();
    const bool at_capacity = count >= data::max_presets;

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::presetsAdd)) +
        presets_side_button_extra;

    button_style add_style;
    add_style.alpha = alpha;
    add_style.disabled = at_capacity || !ready;

    if (engine::ui::button(frame, widget_key("presets-add"),
                           {
                               .x = content.x,
                               .y = content.y,
                               .w = add_width,
                               .h = engine::ui::row_height,
                           },
                           engine::i18n::tr(engine::i18n::key::presetsAdd),
                           add_style) &&
        entry.preset_add() != nullptr) {
        view.preset_index = entry.presets.size() - 1;
        editor.presets_message.at(0) = '\0';
    }

    const float delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        presets_side_button_extra;

    const rect delete_box{
        .x = content.x,
        .y = body_bottom - engine::ui::row_height,
        .w = delete_width,
        .h = engine::ui::row_height,
    };

    button_style delete_style;
    delete_style.alpha = alpha;
    delete_style.disabled = count == 0 || !ready;

    if (engine::ui::button(frame, widget_key("presets-delete"), delete_box,
                           engine::i18n::tr(engine::i18n::key::commonDelete),
                           delete_style) &&
        view.preset_index < count) {
        entry.preset_remove(view.preset_index);
        editor.presets_message.at(0) = '\0';
    }

    return delete_box;
}

/** The rows hidden by the clip keep their hit boxes, so the add and delete
    buttons and the frame padding must claim presses first. */
void block_presses_outside_list(frame_state &frame, const rect &content,
                                const rect &list_box, const rect &delete_box) {
    const widget_id top_id = widget_key("presets-list-top");
    const widget_id bottom_id = widget_key("presets-list-bottom");

    engine::ui::pressable(frame, top_id,
                          {
                              .x = content.x,
                              .y = content.y,
                              .w = content.w,
                              .h = std::max(0.0f, list_box.y - content.y),
                          },
                          frame.state(top_id), true);

    engine::ui::pressable(
        frame, bottom_id,
        {
            .x = content.x,
            .y = list_box.y + list_box.h,
            .w = content.w,
            .h =
                std::max(0.0f, delete_box.bottom() - (list_box.y + list_box.h)),
        },
        frame.state(bottom_id), true);
}

/** Draws one preset row through the list's clip and reports whether it was
    pressed. */
bool draw_preset_row(frame_state &frame, const rect &list_box, const rect &row,
                     std::size_t index, std::string_view name, bool selected,
                     float alpha, bool ready) {
    const engine::ui::corners row_radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    frame.draw->push_clip(list_box);

    if (selected) {
        frame.draw->fill_rounded(
            row, engine::ui::theme::accent_soft.scaled_alpha(alpha),
            row_radius);
    }

    if (frame.hot(row)) {
        frame.draw->fill_rounded(
            row, engine::ui::theme::control_hover.scaled_alpha(alpha),
            row_radius);
    }

    const widget_id row_id = widget_key("preset-row", index);

    const bool pressed =
        engine::ui::pressable(frame, row_id, row, frame.state(row_id), ready);

    frame.draw->push_clip(row);

    label(frame,
          {
              .x = row.x + list_inset,
              .y = row.y,
              .w = std::max(0.0f, row.w - list_inset * 2.0f),
              .h = row.h,
          },
          name, engine::ui::theme::body_size,
          engine::ui::theme::body_text.scaled_alpha(alpha));

    frame.draw->pop_clip();
    frame.draw->pop_clip();

    return pressed;
}
} // namespace

/** Lays out the left preset-name column inside its framed panel and reports the
    pressed row, or null. */
std::optional<std::size_t>
draw_preset_names(core::state &game, frame_state &frame, data::character &entry,
                  character_state &view, const rect &content, float body_bottom,
                  bool ready, float alpha) {
    const std::size_t count = entry.presets.size();

    const rect delete_box = draw_preset_list_buttons(
        game, frame, entry, view, content, body_bottom, ready, alpha);

    const float frame_top = content.y + engine::ui::row_height + list_gap;

    const rect frame_box{
        .x = content.x,
        .y = frame_top,
        .w = content.w,
        .h = std::max(0.0f, delete_box.y - list_gap - frame_top),
    };

    const engine::ui::corners frame_radius =
        engine::ui::uniform_corners(engine::ui::theme::card_radius);

    frame.draw->fill_rounded(
        frame_box, engine::ui::theme::panel.scaled_alpha(alpha), frame_radius);

    frame.draw->stroke(frame_box, engine::ui::theme::border.scaled_alpha(alpha),
                       frame_radius, engine::ui::theme::stroke);

    const rect list_box{
        .x = frame_box.x + list_padding,
        .y = frame_box.y + list_padding,
        .w = std::max(0.0f, frame_box.w - list_padding * 2.0f),
        .h = std::max(0.0f, frame_box.h - list_padding * 2.0f),
    };

    if (count == 0) {
        const float empty_line =
            frame.text->line_height(engine::ui::make_text_style(
                caption_size, engine::ui::theme::secondary));

        label(frame,
              {
                  .x = list_box.x + list_inset,
                  .y = list_box.y,
                  .w = std::max(0.0f, list_box.w - list_inset * 2.0f),
                  .h = empty_line,
              },
              engine::i18n::tr(engine::i18n::key::presetsEmpty), caption_size,
              engine::ui::theme::secondary.scaled_alpha(alpha));

        return std::nullopt;
    }

    const float rows_height = static_cast<float>(count) * row_pitch;

    if (rows_height > list_box.h) {
        block_presses_outside_list(frame, content, list_box, delete_box);
    }

    const float offset = engine::ui::scroll_area(
        frame, widget_key("presets-scroll"), list_box, rows_height);

    std::optional<std::size_t> pressed;

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = list_box.x,
            .y = list_box.y + (static_cast<float>(index) * row_pitch) - offset,
            .w = std::max(0.0f, list_box.w - scrollbar_width),
            .h = engine::ui::row_height,
        };

        if (draw_preset_row(frame, list_box, row, index,
                            entry.presets.at(index).name,
                            index == view.preset_index, alpha, ready)) {
            pressed = index;
        }
    }

    engine::ui::scroll_area_end(
        frame, widget_key("presets-scroll"), list_box,
        {.content_height = rows_height, .offset = offset}, alpha);

    return pressed;
}
} // namespace manotete::game::ui
