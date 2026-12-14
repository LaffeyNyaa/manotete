#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

bool draw_list_row(frame_state &frame, const widget_id &id, const rect &box,
                   const recording::recording_info &entry, bool selected) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed = engine::ui::pressable(frame, id, box, widget, true);

    engine::ui::color face =
        selected ? theme::control_hover
                 : engine::ui::mix(theme::control, theme::control_hover,
                                   widget.hover);

    face = engine::ui::mix(face, theme::control_press, widget.press);

    const engine::ui::color line =
        selected
            ? theme::accent
            : engine::ui::mix(theme::border, theme::border_hover, widget.hover);

    const corners radius = engine::ui::uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(box, face, radius);
    frame.draw->stroke(box, line, radius, theme::stroke);

    const float line_top =
        box.y + ((list_row_height - row_first_line - row_second_line) * 0.5f);

    const float text_width = box.w - (row_text_padding * 2.0f);
    const float map_width = text_width * 0.42f;
    const float room_width = text_width - map_width - action_gap;

    const std::string_view room = entry.meta.room_name.empty()
                                      ? std::string_view(entry.name)
                                      : std::string_view(entry.meta.room_name);

    engine::ui::text_style room_style = engine::ui::make_text_style(
        18, theme::body_text, text_align::Left, row_first_line);

    room_style.ellipsis = true;

    frame.text->draw(*frame.draw, room,
                     {
                         .x = box.x + row_text_padding,
                         .y = line_top,
                         .w = room_width,
                         .h = row_first_line,
                     },
                     room_style);

    engine::ui::text_style map_style = engine::ui::make_text_style(
        16, theme::secondary, text_align::Right, row_first_line);

    map_style.ellipsis = true;

    frame.text->draw(
        *frame.draw, entry.meta.map_name,
        {
            .x = box.x + row_text_padding + room_width + action_gap,
            .y = line_top,
            .w = map_width,
            .h = row_first_line,
        },
        map_style);

    frame.text->draw(*frame.draw, wall_clock(entry.meta.start_ms),
                     {
                         .x = box.x + row_text_padding,
                         .y = line_top + row_first_line,
                         .w = text_width,
                         .h = row_second_line,
                     },
                     engine::ui::make_text_style(16, theme::secondary,
                                                 text_align::Left,
                                                 row_second_line));

    return pressed;
}

/** Draws the four library actions with one shared width: filling the column
    takes priority over per-label measurement, except when a label would clip.
 */
void draw_actions(core::state &game, frame_state &frame,
                  recording_manager_state &state, const rect &content,
                  float top) {
    const std::array<std::string_view, 4> labels{
        engine::i18n::tr(key::recordingActionRename),
        engine::i18n::tr(key::commonDelete),
        engine::i18n::tr(key::commonImport),
        engine::i18n::tr(key::commonExport),
    };

    const std::array<widget_id, 4> ids{
        widget_key("recording-rename"),
        widget_key("recording-delete"),
        widget_key("recording-import"),
        widget_key("recording-export"),
    };

    const std::size_t count = game.recordings->entries().size();
    const bool busy = game.recordings->scanning() || game.recordings->busy();
    const bool selected = count > 0 && state.selected < count;

    const std::array<bool, 4> enabled{
        selected && !busy,
        selected && !busy,
        !busy,
        selected && !busy,
    };

    const float measured = std::ranges::max(
        labels | std::views::transform([&frame](std::string_view label) {
            return button_width(frame, label);
        }));

    const float width =
        std::max((content.w - (action_gap * 3.0f)) / 4.0f, measured);

    float x = content.x;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.disabled = !enabled.at(index);

        const rect box{
            .x = x,
            .y = top,
            .w = width,
            .h = engine::ui::row_height,
        };

        const bool pressed = engine::ui::button(frame, ids.at(index), box,
                                                labels.at(index), style);

        x += width + action_gap;

        if (!pressed || !enabled.at(index)) {
            continue;
        }

        switch (index) {
        case 0:
            store_text(state.name.data(), state.name.size(),
                       game.recordings->entries().at(state.selected).name);

            state.name_focus = true;
            state.rename_open = true;
            state.rename_modal.target = 1.0f;

            break;
        case 1:
            state.delete_open = true;
            state.delete_modal.target = 1.0f;
            break;
        case 2:
            state.pending_action = recording_manager_state::action::Import;

            core::open_dialog(game, core::dialog_kind::RecordingImport,
                              key::recordingFilter, "manoteterecord");

            break;

        case 3: {
            state.pending_action = recording_manager_state::action::Export;
            game.recording_export_index = state.selected;

            std::string suggested =
                game.recordings->entries().at(state.selected).name;

            suggested += recording::package_extension;

            core::open_save_dialog(game, core::dialog_kind::RecordingExport,
                                   key::recordingFilter, "manoteterecord",
                                   suggested);

            break;
        }
        default:
            break;
        }
    }
}
} // namespace

void draw_list_column(core::state &game, frame_state &frame,
                      recording_manager_state &state,
                      const column_boxes &boxes) {
    const corners panel_radius =
        engine::ui::uniform_corners(theme::panel_radius);

    frame.draw->fill_rounded(boxes.left_panel, theme::panel, panel_radius);

    frame.draw->stroke(boxes.left_panel, theme::border, panel_radius,
                       theme::stroke);

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    const std::size_t count = entries.size();
    const bool scanning = game.recordings->scanning();

    if (scanning || count == 0) {
        const std::string_view text = engine::i18n::tr(
            scanning ? key::recordingListLoading : key::recordingListEmpty);

        label(frame, boxes.list, text, 18, theme::secondary,
              text_align::Center);
    } else {
        const float step = list_row_height + list_row_gap;

        const float content_height =
            (static_cast<float>(count) * step) - list_row_gap;

        if (state.reveal_selection) {
            reveal_selection(frame, state, boxes.list, content_height);
            state.reveal_selection = false;
        }

        const float offset = engine::ui::scroll_area(
            frame, widget_key("recording-list"), boxes.list, content_height);

        state.list_scroll = offset;

        // A visible scrollbar owns the strip at the right edge of the view, so
        // a row stops short of it instead of painting under the thumb.
        const float gutter = content_height > boxes.list.h
                                 ? engine::ui::widget_detail::scroll_gutter
                                 : 0.0f;

        for (std::size_t index = 0; index < count; ++index) {
            const rect row{
                .x = boxes.list.x,
                .y = boxes.list.y - offset + (static_cast<float>(index) * step),
                .w = boxes.list.w - gutter,
                .h = list_row_height,
            };

            if (row.bottom() < boxes.list.y || row.y > boxes.list.bottom()) {
                continue;
            }

            if (draw_list_row(frame, widget_key("recording-row", index), row,
                              entries.at(index), index == state.selected)) {
                state.selected = index;
            }
        }

        engine::ui::scroll_area_end(
            frame, widget_key("recording-list"), boxes.list,
            {.content_height = content_height, .offset = offset});
    }

    draw_actions(game, frame, state, boxes.left_content, boxes.actions_top);
}
} // namespace manotete::game::ui
