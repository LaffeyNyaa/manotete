#pragma once

#include <cstdint>
#include <string_view>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/play/room.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

/** Builds a text style for the play panels and their modals. */
text_style make_style(int size, const color &tint, text_align align,
                      float line_height);

/** The character name a player is listed with; points into the room data, or
    the localized `None` while the player has not picked a character yet. */
std::string_view display_character_name(const play::player &player);

/** The name a player is listed with; points into the room data. */
std::string_view display_player_name(const play::player &player);

/** How many players the panels list, read from the room model so the server
    panel, the kick window and the room's own count can never disagree. */
std::uint32_t listed_players(const play::room &room);

/** The area a play panel draws into, below the page header. */
rect overlay_body(const frame_state &frame);

/** Draws the server summary panel. */
void draw_server(core::state &game, frame_state &frame, play_state &state,
                 float opacity);

/** Draws the admin panel with its login and kick entries. */
void draw_admin(core::state &game, frame_state &frame, play_state &state,
                float opacity);

/** Draws the admin login modal while it fades; `focus_input` focuses the
    password field on the frame the modal opens. */
void draw_login_modal(core::state &game, frame_state &frame, play_state &state,
                      bool open, bool focus_input);

/** Draws the kick player modal while it fades. */
void draw_kick_modal(core::state &game, frame_state &frame, play_state &state,
                     bool open);

} // namespace mano::game::ui
