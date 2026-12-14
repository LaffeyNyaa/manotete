#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

void draw_thumbnail(core::state &game, frame_state &frame, const rect &box,
                    const std::string &path, float opacity) {
    const corners radius = engine::ui::uniform_corners(theme::card_radius);
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    frame.draw->fill_rounded(box, theme::control.scaled_alpha(alpha), radius);

    const engine::gpu::texture_id texture =
        path.empty() ? engine::gpu::texture_none : game.assets->texture(path);

    if (texture == engine::gpu::texture_none) {
        label(frame, box, engine::i18n::tr(key::loadingTitle), 18,
              theme::secondary.scaled_alpha(alpha), text_align::Center);
    } else {
        const std::pair<int, int> size = game.gpu->texture_size(texture);

        const float aspect = size.first > 0 && size.second > 0
                                 ? static_cast<float>(size.first) /
                                       static_cast<float>(size.second)
                                 : 1.0f;

        engine::ui::image_style style;
        style.radius = radius;
        style.cover = true;
        style.tint = style.tint.scaled_alpha(alpha);

        frame.draw->image(texture, box, style, aspect);
    }

    frame.draw->stroke(box, theme::border.scaled_alpha(alpha), radius,
                       theme::stroke);
}

void draw_details(frame_state &frame, const rect &area,
                  const recording::recording_info &entry, float opacity) {
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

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
        engine::ui::scroll_area(frame, scroll_id, area, content_height);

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

        field_label(frame, row.label, labels.at(index), alpha);

        engine::ui::text_style style = engine::ui::make_text_style(
            18, theme::body_text.scaled_alpha(alpha), text_align::Left,
            row.control.h);

        style.ellipsis = true;

        frame.text->draw(*frame.draw, values.at(index), row.control, style);
    }

    if (entry.meta.recovered) {
        const float top =
            area.y - offset + (static_cast<float>(labels.size()) * step);

        if (top + recovered_height >= area.y && top <= area.bottom()) {
            label(frame,
                  {.x = area.x, .y = top, .w = width, .h = recovered_height},
                  engine::i18n::tr(key::recordingRecovered), 16,
                  theme::secondary.scaled_alpha(alpha));
        }
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, area,
        {.content_height = content_height, .offset = offset}, alpha);
}
} // namespace

void draw_details_column(core::state &game, frame_state &frame,
                         recording_manager_state &state,
                         const column_boxes &boxes) {
    const corners panel_radius =
        engine::ui::uniform_corners(theme::panel_radius);

    frame.draw->fill_rounded(boxes.right_panel, theme::panel, panel_radius);

    frame.draw->stroke(boxes.right_panel, theme::border, panel_radius,
                       theme::stroke);

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    const bool selected = state.selected < entries.size();

    const bool busy = game.recordings->scanning() || game.recordings->busy();

    const std::string_view play_label = engine::i18n::tr(key::recordingPlay);

    const float play_width = button_width(frame, play_label);

    const rect play_box{
        .x = boxes.right_content.right() - play_width,
        .y = boxes.right_content.bottom() - engine::ui::row_height,
        .w = play_width,
        .h = engine::ui::row_height,
    };

    const float alpha = std::clamp(state.details_fade.current, 0.0f, 1.0f);

    for (const recording::recording_info &entry : entries) {
        if (entry.directory != state.details_directory) {
            continue;
        }

        const float available =
            std::max(0.0f, boxes.right_content.h - engine::ui::row_height -
                               thumbnail_gap);

        const float size =
            std::min({thumbnail_size, boxes.right_content.w, available});

        const rect thumbnail{
            .x = boxes.right_content.x,
            .y = boxes.right_content.y,
            .w = size,
            .h = size,
        };

        draw_thumbnail(game, frame, thumbnail, thumbnail_path(entry),
                       alpha * state.thumbnail_fade.current);

        const rect details{
            .x = boxes.right_content.x,
            .y = thumbnail.bottom() + thumbnail_gap,
            .w = boxes.right_content.w,
            .h =
                std::max(0.0f, play_box.y - thumbnail_gap - thumbnail.bottom()),
        };

        draw_details(frame, details, entry, alpha);

        break;
    }

    engine::ui::button_style style;
    style.primary = true;
    style.alpha = alpha;
    style.disabled = !selected || busy || !entries.at(state.selected).playable;

    if (engine::ui::button(frame, widget_key("recording-play"), play_box,
                           play_label, style) &&
        selected && !busy && entries.at(state.selected).playable) {
        core::start_recording_playback(game,
                                       entries.at(state.selected).directory);
    }
}
} // namespace manotete::game::ui
