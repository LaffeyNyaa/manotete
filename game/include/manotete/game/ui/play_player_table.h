#ifndef MANOTETE_GAME_UI_PLAY_PLAYER_TABLE_H
#define MANOTETE_GAME_UI_PLAY_PLAYER_TABLE_H

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The table's row metrics: the kick window draws the same table as the server
/// panel rather than a lookalike that could drift away from it, so both place
/// their rows and their footer against one set of numbers.
inline constexpr float table_gap = 16.0F;

inline constexpr float table_row_height = 30.0F;

/// One table's columns and how many of them sit left-aligned; bundled because a
/// count next to the width span can silently trade places with it.
struct table_columns {
    std::span<const std::string_view> labels;
    std::span<const float> widths;
    int left_count = 0;
};

/// The width of one player table and the action column it reserves; bundled
/// because both are plain floats and swapping them would resize the wrong
/// column.
struct player_table_width {
    float row = 0.0F;
    float action = 0.0F;
    bool include_action = false;
};

/// The four column widths of a player table: the three text columns split the
/// row, and the action column takes the room the kick button needs when it is
/// present.
std::array<float, 4> player_table_columns(const player_table_width &width);

/// One player row's three borrowed text cells; bundled because swapping them
/// would put the ping under the character heading.
struct player_row_text {
    std::string_view player;
    std::string_view character;
    std::string_view ping;
};

struct play_player_table_helpers {
    /// A player's ping as localized text, written into the caller's buffer so a
    /// table builds every row without allocating a string per line.
    static std::string_view ping_text(std::uint32_t ping, std::string &buffer);

    /// Draws a table's head row over the same column widths its body rows use,
    /// so a label never sits apart from the values under it.
    static void draw_table_head(engine::ui::frame &frame,
                                const engine::ui::rect &row,
                                const table_columns &columns,
                                float opacity = 1.0F);

    /// Draws the player, character and ping cells of one row in the first three
    /// columns; the action column is left to the caller.
    static void draw_player_row(engine::ui::frame &frame,
                                const engine::ui::rect &row,
                                const std::array<float, 4> &widths,
                                const player_row_text &text, float opacity);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_PLAYER_TABLE_H
