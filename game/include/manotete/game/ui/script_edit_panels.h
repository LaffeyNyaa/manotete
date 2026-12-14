#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_PANELS_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_PANELS_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
using engine::ui::frame_state;
using engine::ui::rect;

inline constexpr std::size_t actor_rows = 4;

inline constexpr std::size_t actor_fields = 3;

/** The column padding and section spacing both side columns lay their content
    out with, in dp. */
inline constexpr float panel_padding_x = 16.0f;

inline constexpr float panel_padding_y = 14.0f;
inline constexpr float section_margin_top = 10.0f;
inline constexpr float section_height = 26.0f;
inline constexpr float section_line_height = 24.0f;
inline constexpr float section_glyph_offset = 3.0f;
inline constexpr float section_margin_bottom = 8.0f;

/** The scroll region the left column registers. The name lives here because a
    navigation hook outside the column has to reset the very id the column draws
    with, and a drifted copy would silently reset nothing. */
inline constexpr std::string_view left_scroll_name = "script-left-scroll";

/** The scroll region of the voice panel in the right column. */
inline constexpr std::string_view right_scroll_name = "script-right-scroll";

/** The chrome regions of the editor, in dp. */
rect editor_top_bar(const frame_state &frame);

rect editor_bars(const frame_state &frame);
rect editor_left_column(const frame_state &frame);
rect editor_right_column(const frame_state &frame);
rect editor_stage(const frame_state &frame);

bool close_dropdowns(script_state &state, const bool *keep);

/** Returns both side columns to the top of their content. Navigation lands on a
    dialogue whose content is shorter than what the previous one scrolled to, so
    a kept offset would leave the new line's fields above the visible band. */
void reset_column_scroll(core::state &game);

void draw_top_bar(core::state &game, frame_state &frame, script_state &state,
                  float alpha);

void draw_bars(core::state &game, frame_state &frame, script_state &state,
               float alpha);

void draw_left_column(core::state &game, frame_state &frame,
                      script_state &state, float alpha);

/** Draws the chrome around the stage, fading it in and out with the pointer. */
void draw_script_edit_panels(core::state &game);
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_PANELS_H
