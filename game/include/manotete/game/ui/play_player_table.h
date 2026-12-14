#ifndef MANOTETE_GAME_UI_PLAY_PLAYER_TABLE_H
#define MANOTETE_GAME_UI_PLAY_PLAYER_TABLE_H

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/** The table's row metrics: the kick window draws the same table as the server
    panel rather than a lookalike that could drift away from it, so both place
    their rows and their footer against one set of numbers. */
inline constexpr float table_gap = 16.0f;

inline constexpr float table_row_height = 30.0f;
inline constexpr int table_body_size = 18;

/** One table's columns and how many of them sit left-aligned; bundled because a
    count next to the width span can silently trade places with it. */
struct table_columns {
    std::span<const std::string_view> labels;
    std::span<const float> widths;
    int left_count = 0;
};

/** Draws a table's head row over the same column widths its body rows use, so a
    label never sits apart from the values under it. */
void draw_table_head(engine::ui::frame_state &frame,
                     const engine::ui::rect &row, const table_columns &columns,
                     float opacity = 1.0f);

/** A player's ping as localized text, written into the caller's buffer so a
    table builds every row without allocating a string per line. */
std::string_view ping_text(std::uint32_t ping, std::string &buffer);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_PLAYER_TABLE_H
