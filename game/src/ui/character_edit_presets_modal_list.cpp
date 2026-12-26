#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/preset_name_list.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::preset_name_list;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

constexpr float list_row_gap = 4.0F;
constexpr float list_inset = 8.0F;
constexpr float row_pitch = engine::ui::row_height + list_row_gap;
constexpr float list_gap = 10.0F;
constexpr float list_padding = 6.0F;
} // namespace

std::optional<std::size_t> ui::editor_host::draw_preset_names(
    frame &frame, data::character &entry, character_state &view,
    const rect &content, float body_bottom, bool ready, float alpha) const {
    core::game &game = owner();
    const std::size_t count = entry.presets.size();

    const rect delete_box = preset_name_list::draw_buttons(
        game, frame, entry, view, content, body_bottom, ready, alpha);

    const float frame_top = content.y + engine::ui::row_height + list_gap;

    const rect frame_box{
        .x = content.x,
        .y = frame_top,
        .w = content.w,
        .h = std::max(0.0F, delete_box.y - list_gap - frame_top),
    };

    frame.surfaces().panel_surface(frame_box,
                                   {
                                       .face = engine::ui::theme::panel,
                                       .line = engine::ui::theme::border,
                                       .radius = engine::ui::theme::card_radius,
                                   },
                                   alpha);

    const rect list_box{
        .x = frame_box.x + list_padding,
        .y = frame_box.y + list_padding,
        .w = std::max(0.0F, frame_box.w - list_padding * 2.0F),
        .h = std::max(0.0F, frame_box.h - list_padding * 2.0F),
    };

    if (count == 0) {
        const float empty_line =
            frame.surfaces().text().line_height(engine::ui::make_text_style(
                engine::ui::theme::small_size, engine::ui::theme::secondary));

        screen_helpers::label(
            frame,
            {
                .x = list_box.x + list_inset,
                .y = list_box.y,
                .w = std::max(0.0F, list_box.w - list_inset * 2.0F),
                .h = empty_line,
            },
            engine::i18n::tr(engine::i18n::key::presetsEmpty),
            engine::ui::theme::small_size,
            engine::ui::theme::secondary.scaled_alpha(alpha));

        return std::nullopt;
    }

    const float rows_height = static_cast<float>(count) * row_pitch;

    const float offset = frame.scrolling().scroll_area(
        widget_key("presets-scroll"), list_box, rows_height);

    std::optional<std::size_t> pressed;

    const float row_width =
        engine::ui::widget_detail::scroll_content_width(list_box, rows_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = list_box.x,
            .y = list_box.y + (static_cast<float>(index) * row_pitch) - offset,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        if (preset_name_list::draw_row(
                frame, row, index, entry.presets.at(index).name,
                index == view.preset_index, alpha, ready)) {
            pressed = index;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("presets-scroll"), list_box,
        {.content_height = rows_height, .offset = offset}, alpha);

    return pressed;
}
} // namespace manotete::game::ui
