#include "manotete/game/ui/play_player_table.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

std::string_view play_player_table_helpers::ping_text(std::uint32_t ping,
                                                      std::string &buffer) {
    buffer = engine::i18n::format(engine::i18n::key::pingValue,
                                  static_cast<int>(ping));

    return buffer;
}

void play_player_table_helpers::draw_table_head(frame &frame, const rect &row,
                                                const table_columns &columns,
                                                float opacity) {
    float x = row.x;

    for (std::size_t index = 0; index < columns.labels.size(); ++index) {
        const float width = columns.widths.subspan(index, 1).front();

        const rect cell{
            .x = x,
            .y = row.y,
            .w = width,
            .h = row.h,
        };

        const bool right = std::cmp_greater_equal(index, columns.left_count);

        screen_helpers::label(
            frame, cell, columns.labels.subspan(index, 1).front(),
            engine::ui::theme::small_size,
            engine::ui::theme::secondary.scaled_alpha(opacity),
            right ? engine::ui::text_align::Right
                  : engine::ui::text_align::Left);

        x += width;
    }
}

std::array<float, 4> player_table_columns(const player_table_width &width) {
    if (!width.include_action) {
        return {
            width.row * 0.4F,
            width.row * 0.4F,
            width.row * 0.2F,
            0.0F,
        };
    }

    const float text = std::max(0.0F, width.row - width.action);
    const float player = text * 0.4286F;
    const float character = text * 0.3810F;

    return {
        player,
        character,
        text - player - character,
        width.action,
    };
}

void play_player_table_helpers::draw_player_row(
    frame &frame, const rect &row, const std::array<float, 4> &widths,
    const player_row_text &text, float opacity) {
    engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(opacity),
        engine::ui::text_align::Left, table_row_height);

    style.ellipsis = true;

    const std::array<std::string_view, 3> cells{
        text.player,
        text.character,
        text.ping,
    };

    float x = row.x;

    for (std::size_t index = 0; index < cells.size(); ++index) {
        const float width = widths.at(index);

        frame.surfaces().text().draw(
            frame.surfaces().draw(), cells.at(index),
            {.x = x, .y = row.y, .w = width, .h = row.h}, style);

        x += width;
    }
}
} // namespace manotete::game::ui
