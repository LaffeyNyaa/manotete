#ifndef MANOTETE_GAME_UI_SCRIPT_BAR_CONTROLS_H
#define MANOTETE_GAME_UI_SCRIPT_BAR_CONTROLS_H

#include <array>
#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_edit_bars_internal_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::text_style;
using script_edit::bar_row_layout;
using script_edit::top_bar_geometry;
using script_edit::top_bar_layout;

/// Measurement and drawing of the script editor's operation bars and top bar,
/// so the host only decides when either bar is painted.
struct script_bar_controls {
    static bar_row_layout measure_bar_row(const frame &frame,
                                          const text_style &readout_style,
                                          std::string_view readout);

    static void apply_nav_prev(core::game &game, script_state &state,
                               bool scene_row);

    static void apply_nav_next(core::game &game, script_state &state,
                               bool scene_row);

    static void draw_bar_ops(core::game &game, frame &frame,
                             script_state &state, float alpha, float y,
                             bool scene_row, const bar_row_layout &layout,
                             const std::array<std::string_view, 6> &labels,
                             const std::array<bool, 6> &enabled);

    static top_bar_layout measure_top_bar(const frame &frame, core::game &game,
                                          const script_state &state,
                                          const top_bar_geometry &geometry);

    static void draw_top_buttons(core::game &game, frame &frame, float alpha,
                                 const top_bar_layout &layout);

    static void draw_back_and_title(core::game &game, frame &frame, float alpha,
                                    float &right_edge);

    static void draw_bar_row(core::game &game, frame &frame,
                             script_state &state, float alpha, float y,
                             bool scene_row);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_BAR_CONTROLS_H
