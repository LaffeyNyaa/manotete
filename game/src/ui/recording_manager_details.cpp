#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
struct recording_manager_details_local {

    static void draw_thumbnail(core::game &game, frame &frame, const rect &box,
                               const std::string &path, float opacity);

    static void draw_details(frame &frame, const rect &area,
                             const recording::recording_info &entry,
                             float opacity);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

void recording_manager_details_local::draw_thumbnail(core::game &game,
                                                     frame &frame,
                                                     const rect &box,
                                                     const std::string &path,
                                                     float opacity) {
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    const engine::gpu::texture_id texture =
        path.empty() ? engine::gpu::texture_none : game.assets()->texture(path);

    float aspect = 1.0F;

    if (texture != engine::gpu::texture_none) {
        const std::pair<int, int> size = game.gpu()->texture_size(texture);

        if (size.first > 0 && size.second > 0) {
            aspect = static_cast<float>(size.first) /
                     static_cast<float>(size.second);
        }
    }

    card_surface_helpers::draw_card_face(frame, card_geometry_for(box),
                                         {
                                             .tint = theme::control,
                                             .border = theme::border,
                                             .image = texture,
                                             .image_aspect = aspect,
                                             .fit = card_fit::Cover,
                                             .opacity = alpha,
                                         });

    if (texture == engine::gpu::texture_none) {
        screen_helpers::label(frame, box, engine::i18n::tr(key::loadingTitle),
                              18, theme::secondary.scaled_alpha(alpha),
                              text_align::Center);
    }
}

void recording_manager_details_local::draw_details(
    frame &frame, const rect &area, const recording::recording_info &entry,
    float opacity) {
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    const std::array<std::string_view, 5> labels{
        engine::i18n::tr(key::labelRoom),
        engine::i18n::tr(key::mapName),
        engine::i18n::tr(key::recordingStartTime),
        engine::i18n::tr(key::recordingEndTime),
        engine::i18n::tr(key::recordingDuration),
    };

    const std::uint64_t total_seconds = entry.meta.duration_ms / 1000;

    const std::array<std::string, 5> values{
        entry.meta.room_name,
        entry.meta.map_name,
        wall_clock(entry.meta.start_ms),
        wall_clock(entry.meta.end_ms),
        engine::i18n::format(key::recordingDurationValue,
                             static_cast<int>(total_seconds / 60),
                             static_cast<int>(total_seconds % 60)),
    };

    const float step = engine::ui::row_height + row_gap;

    const auto lines =
        static_cast<float>(labels.size() + (entry.meta.recovered ? 1 : 0));

    const float content_height = (lines * step) - row_gap;

    const engine::ui::widget_id scroll_id = widget_key("recording-details");

    // A short landscape window cannot fit five detail rows under the
    // thumbnail, so the row band scrolls inside the panel instead of losing
    // its last lines below the play button.
    const float offset =
        frame.scrolling().scroll_area(scroll_id, area, content_height);

    const float width =
        engine::ui::widget_detail::scroll_content_width(area, content_height);

    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float top = area.y - offset + (static_cast<float>(index) * step);

        if (top + engine::ui::row_height < area.y || top > area.bottom()) {
            continue;
        }

        const rect band{
            .x = area.x,
            .y = top,
            .w = width,
            .h = engine::ui::row_height,
        };

        const row_boxes row = split_row(band, top);

        screen_helpers::field_label(frame, row.label, labels.at(index), alpha);

        engine::ui::text_style style = engine::ui::make_text_style(
            18, theme::body_text.scaled_alpha(alpha), text_align::Left,
            row.control.h);

        style.ellipsis = true;

        frame.surfaces().text().draw(frame.surfaces().draw(), values.at(index),
                                     row.control, style);
    }

    if (entry.meta.recovered) {
        const float top =
            area.y - offset + (static_cast<float>(labels.size()) * step);

        if (top + recovered_height >= area.y && top <= area.bottom()) {
            screen_helpers::label(
                frame,
                {.x = area.x, .y = top, .w = width, .h = recovered_height},
                engine::i18n::tr(key::recordingRecovered), 16,
                theme::secondary.scaled_alpha(alpha));
        }
    }

    frame.scrolling().scroll_area_end(
        scroll_id, area, {.content_height = content_height, .offset = offset},
        alpha);
}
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

        recording_manager_details_local::draw_thumbnail(
            game, frame, thumbnail, thumbnail_path(entry),
            alpha * state.thumbnail_fade.current);

        const rect details{
            .x = boxes.right_content.x,
            .y = thumbnail.bottom() + thumbnail_gap,
            .w = boxes.right_content.w,
            .h =
                std::max(0.0F, play_box.y - thumbnail_gap - thumbnail.bottom()),
        };

        recording_manager_details_local::draw_details(frame, details, entry,
                                                      alpha);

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
