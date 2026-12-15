#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::point;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

bool draw_list_row(frame_state &frame, const widget_id &id, const rect &box,
                   const recording::recording_info &entry, bool selected) {
    const row_paint paint = list_row(frame, id, box, {.selected = selected});
    const bool pressed = paint.pressed;
    const float blend = paint.blend;

    const float line_top =
        box.y + ((list_row_height - row_first_line - row_second_line) * 0.5F);

    const float text_width = box.w - (row_text_padding * 2.0F);
    const float map_width = text_width * 0.42F;
    const float room_width = text_width - map_width - action_gap;

    const std::string_view room = entry.meta.room_name.empty()
                                      ? std::string_view(entry.name)
                                      : std::string_view(entry.meta.room_name);

    engine::ui::text_style room_style = engine::ui::make_text_style(
        theme::body_size,
        engine::ui::mix(theme::body_text, theme::body_text_hover, blend),
        text_align::Left, row_first_line);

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
        theme::small_size, theme::secondary, text_align::Right, row_first_line);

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

    frame.text->draw(
        *frame.draw, wall_clock(entry.meta.start_ms),
        {
            .x = box.x + row_text_padding,
            .y = line_top + row_first_line,
            .w = text_width,
            .h = row_second_line,
        },
        engine::ui::make_text_style(theme::small_size, theme::secondary,
                                    text_align::Left, row_second_line));

    return pressed;
}

std::array<std::string_view, 4> action_labels() {
    return {
        engine::i18n::tr(key::recordingActionRename),
        engine::i18n::tr(key::commonDelete),
        engine::i18n::tr(key::commonImport),
        engine::i18n::tr(key::commonExport),
    };
}

/** Draws the library actions with one shared width per fold row; `origin`
   anchors the band and `opacity` gates the group so a future column fade takes
   the buttons along. */
void draw_actions(core::state &game, frame_state &frame,
                  recording_manager_state &state, const action_group &group,
                  const point &origin, float opacity) {
    const std::array<std::string_view, 4> labels = action_labels();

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

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.disabled = !enabled.at(index);
        style.alpha = opacity;

        const rect box = action_group_cell(group, origin, index);

        const bool pressed = engine::ui::button(frame, ids.at(index), box,
                                                labels.at(index), style);

        if (!pressed || !enabled.at(index)) {
            continue;
        }

        switch (index) {
        case 0:
            store_text(state.name,
                       game.recordings->entries().at(state.selected).name);

            state.name_focus = true;
            state.rename_open = true;
            state.rename_modal.sync(true);

            break;
        case 1:
            state.delete_open = true;
            state.delete_modal.sync(true);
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
    engine::ui::panel_surface(frame, boxes.left_panel,
                              {.face = theme::panel, .line = theme::border});

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    const std::size_t count = entries.size();
    const bool scanning = game.recordings->scanning();

    const std::array<std::string_view, 4> labels = action_labels();

    const button_metrics metrics;

    const action_group group =
        measure_action_group(frame, boxes.left_content, labels, metrics,
                             action_gap, engine::ui::row_height);

    // The foldable group decides the list's own bottom edge, so a folded row
    // pair never covers the list's last card.
    const point actions_origin{
        .x = boxes.left_content.x,
        .y = boxes.left_content.bottom() -
             action_group_band(group, labels.size()),
    };

    const rect list_box{
        .x = boxes.list.x,
        .y = boxes.list.y,
        .w = boxes.list.w,
        .h = std::max(0.0F, actions_origin.y - actions_gap - boxes.list.y),
    };

    if (scanning || count == 0) {
        const std::string_view text = engine::i18n::tr(
            scanning ? key::recordingListLoading : key::recordingListEmpty);

        label(frame, list_box, text, theme::body_size, theme::secondary,
              text_align::Center);
    } else {
        const float step = list_row_height + list_row_gap;

        const float content_height =
            (static_cast<float>(count) * step) - list_row_gap;

        if (state.reveal_selection) {
            reveal_selection(frame, state, list_box, content_height);
            state.reveal_selection = false;
        }

        const float offset = engine::ui::scroll_area(
            frame, widget_key("recording-list"), list_box, content_height);

        state.list_scroll = offset;

        const float row_width = engine::ui::widget_detail::scroll_content_width(
            list_box, content_height);

        for (std::size_t index = 0; index < count; ++index) {
            const rect row{
                .x = list_box.x,
                .y = list_box.y - offset + (static_cast<float>(index) * step),
                .w = row_width,
                .h = list_row_height,
            };

            if (row.bottom() < list_box.y || row.y > list_box.bottom()) {
                continue;
            }

            if (draw_list_row(frame, widget_key("recording-row", index), row,
                              entries.at(index), index == state.selected)) {
                state.selected = index;
            }
        }

        engine::ui::scroll_area_end(
            frame, widget_key("recording-list"), list_box,
            {.content_height = content_height, .offset = offset}, 1.0F);
    }

    draw_actions(game, frame, state, group, actions_origin, 1.0F);
}
} // namespace manotete::game::ui
