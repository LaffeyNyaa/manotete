#pragma once

#include "mano/engine/ui/frame.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::text_align;
using engine::ui::text_style;

inline constexpr float footer_height = 40.0f;
inline constexpr float wide_button_padding = 16.0f;
inline constexpr float checkbox_size = 24.0f;
inline constexpr int label_size = 16;
inline constexpr int small_button_size = 16;

inline text_style make_text_style(int size, const color &tint, text_align align,
                                  float line_height) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;

    return style;
}

/** Drops the prepared host roles whose character has been deleted. */
void prune_missing_roles(core::state &game);

/** Opens the host role list, snapshotting the prepared roles so cancel can
    restore them. */
void open_role_modal(core::state &game, new_game_state &state);

/** Starts fading out the role add dialog; its state is released once the fade
    ends. */
void close_role_add_modal(new_game_state &state);

/** Draws the host role list modal while it is open or still fading out. */
void draw_role_modal(frame_state &frame, core::state &game,
                     new_game_state &state);

/** Draws the role add dialog above the role list while it is open or still
    fading out. */
void draw_role_add_modal(frame_state &frame, core::state &game,
                         new_game_state &state);

} // namespace mano::game::ui
