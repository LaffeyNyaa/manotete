#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_details_view.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using detail::recording_details_view;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
} // namespace

void ui::lobby_host::draw_details_column(frame &frame,
                                         recording_manager_state &state,
                                         const column_boxes &boxes) const {
    core::game &game = owner();

    frame.surfaces().panel_surface(
        boxes.right_panel, {.face = theme::panel, .line = theme::border});

    const std::vector<recording::recording_info> &entries =
        game.recordings().library()->entries();

    const bool selected = state.selected < entries.size();

    const bool busy = game.recordings().library()->scanning() ||
                      game.recordings().library()->busy();

    const std::string_view play_label = engine::i18n::tr(key::recordingPlay);

    const float play_width = button_width(frame, play_label);

    const rect play_box{
        .x = boxes.right_content.right() - play_width,
        .y = boxes.right_content.bottom() - engine::ui::row_height,
        .w = play_width,
        .h = engine::ui::row_height,
    };

    const float alpha = state.details_fade.alpha();

    for (const recording::recording_info &entry : entries) {
        if (entry.directory != state.details_directory) {
            continue;
        }

        const float available =
            std::max(0.0F, boxes.right_content.h - engine::ui::row_height -
                               thumbnail_gap);

        const float size =
            std::min({thumbnail_size, boxes.right_content.w, available});

        const rect thumbnail{
            .x = boxes.right_content.x,
            .y = boxes.right_content.y,
            .w = size,
            .h = size,
        };

        recording_details_view::draw_thumbnail(
            game, frame, thumbnail, thumbnail_path(entry),
            alpha * state.thumbnail_fade.current);

        const rect details{
            .x = boxes.right_content.x,
            .y = thumbnail.bottom() + thumbnail_gap,
            .w = boxes.right_content.w,
            .h =
                std::max(0.0F, play_box.y - thumbnail_gap - thumbnail.bottom()),
        };

        recording_details_view::draw_details(frame, details, entry, alpha);

        break;
    }

    engine::ui::button_style style;
    style.primary = true;
    style.alpha = alpha;
    style.disabled = !selected || busy || !entries.at(state.selected).playable;

    if (frame.buttons().button(widget_key("recording-play"), play_box,
                               play_label, style) &&
        selected && !busy && entries.at(state.selected).playable) {
        game.start_recording_playback(entries.at(state.selected).directory);
    }
}
} // namespace manotete::game::ui
