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
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_list_column.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::point;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
} // namespace

void ui::lobby_host::draw_list_column(frame &frame,
                                      recording_manager_state &state,
                                      const column_boxes &boxes) const {
    core::game &game = owner();

    frame.surfaces().panel_surface(
        boxes.left_panel, {.face = theme::panel, .line = theme::border});

    const std::vector<recording::recording_info> &entries =
        game.recordings().library()->entries();

    const std::size_t count = entries.size();
    const bool scanning = game.recordings().library()->scanning();

    const std::array<std::string_view, 4> labels =
        detail::recording_list_column::action_labels();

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

        screen_helpers::label(frame, list_box, text, theme::body_size,
                              theme::secondary, text_align::Center);
    } else {
        const float step = list_row_height + list_row_gap;

        const float content_height =
            (static_cast<float>(count) * step) - list_row_gap;

        if (state.reveal_selection) {
            recording_manager_shared_helpers::reveal_selection(
                frame, state, list_box, content_height);

            state.reveal_selection = false;
        }

        const float offset = frame.scrolling().scroll_area(
            widget_key("recording-list"), list_box, content_height);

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

            if (detail::recording_list_column::draw_list_row(
                    frame, widget_key("recording-row", index), row,
                    entries.at(index), index == state.selected)) {
                state.selected = index;
            }
        }

        frame.scrolling().scroll_area_end(
            widget_key("recording-list"), list_box,
            {.content_height = content_height, .offset = offset}, 1.0F);
    }

    detail::recording_list_column::draw_actions(game, frame, state, group,
                                                actions_origin, 1.0F);
}
} // namespace manotete::game::ui
