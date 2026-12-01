#pragma once

#include <cstddef>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui::script_edit {

using engine::ui::frame_state;
using engine::ui::rect;

/** Actor slots the editor shows at once, and the fields of one slot. */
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

/** The chrome regions of the editor, in dp. */
rect editor_top_bar(const frame_state &frame);

rect editor_bars(const frame_state &frame);
rect editor_left_column(const frame_state &frame);
rect editor_right_column(const frame_state &frame);
rect editor_stage(const frame_state &frame);

/** Closes every editor dropdown except the one that just opened. */
bool close_dropdowns(script_state &state, const bool *keep);

/** Draws the title bar with the map binding and the preview buttons. */
void draw_top_bar(core::state &game, frame_state &frame, script_state &state,
                  float alpha);

/** Draws the scene and dialogue operation bars. */
void draw_bars(core::state &game, frame_state &frame, script_state &state,
               float alpha);

/** Draws the scene properties and the speaker cards. */
void draw_left_column(core::state &game, frame_state &frame,
                      script_state &state, float alpha);

/** Draws the chrome around the stage, fading it in and out with the pointer.
 */
void draw_script_edit_panels(core::state &game);

} // namespace mano::game::ui::script_edit
