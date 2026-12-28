#include "manotete/game/ui/recording_info_view.h"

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
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/recording_wall_clock.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
} // namespace

void recording_info_view::draw_thumbnail(core::game &game, frame &frame,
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

void recording_info_view::draw_details(frame &frame, const rect &area,
                                       const recording::recording_info &entry,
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
        recording_wall_clock::instance().text(entry.meta.start_ms),
        recording_wall_clock::instance().text(entry.meta.end_ms),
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

    const float width = engine::ui::scroll_content_width(area, content_height);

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
} // namespace manotete::game::ui
