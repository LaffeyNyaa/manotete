#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/play/driver.h"
#include "mano/game/play/room.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

/** The colors the main game adds on top of the theme. */
inline constexpr color play_stage_fill = engine::ui::rgb(0x08080C);

inline constexpr color play_dialog_fill = engine::ui::rgb(0x0B0B10, 0xEB);
inline constexpr color play_overlay_dim = engine::ui::rgb(0x000000, 0xC0);
inline constexpr color play_modal_dim = engine::ui::rgb(0x000000, 0xB3);
inline constexpr color play_chat_divider = engine::ui::rgb(0xFFFFFF, 0x10);

/** Longest chat line that may be sent, in code points. */
inline constexpr std::size_t play_chat_max_characters = 60;

/** Whether an open panel, modal or menu hides the hud over the scene. */
inline bool play_chat_blocked(const play_state &state) {
    return state.history_open || state.characters_open || state.server_open ||
           state.admin_open || state.admin_modal_open ||
           state.kick_modal_open || state.move_menu_open ||
           state.stand_menu_open || state.expression_menu_open ||
           state.teleport_menu_open;
}

/** Whether a full-screen layer still covers the hud and the dialog. */
inline bool play_layers_visible(const play_state &state) {
    return play_chat_blocked(state) || state.history.current > 0.0f ||
           state.characters.current > 0.0f || state.server.current > 0.0f ||
           state.admin.current > 0.0f || state.admin_login.current > 0.0f ||
           state.kick.current > 0.0f || state.menus.current > 0.0f;
}

/** Whether one of the option menus is open. */
inline bool play_menu_open(const play_state &state) {
    return state.move_menu_open || state.stand_menu_open ||
           state.expression_menu_open || state.teleport_menu_open;
}

/** Whether a player only exists as a room presence and is never played. */
inline bool play_room_role(const play::player &player) {
    return player.info.virtual_role != 0;
}

/** Whether a player watches without playing a character. */
inline bool play_observer_role(const play::player &player) {
    return player.info.observer != 0;
}

/** Whether the room lists and counts a player. The room model owns that
    judgement, so the server panel, the kick list and the people counts can
    never disagree about who is a member. */
inline bool play_listed_player(const play::player &player) {
    return play::listed(player);
}

/** Whether a player has a card in the present-character panel, which shows the
    scene the listener is in: that scene's unplayed host-supplied role keeps its
    presence card, while an observer has no character to show. */
inline bool play_present_character(const play::room &room,
                                   const play::player &player) {
    const std::int32_t scene = room.current_scene();

    return scene >= 0 && player.info.in_game != 0 &&
           !play_observer_role(player) && player.info.scene == scene;
}

/** A style that only carries the size the labels are measured with. */
inline text_style measure_style(int size) {
    text_style style;
    style.size = size;

    return style;
}

/** The label shortened to `width` and cached in `out`, so a label that already
    fits the button is not copied into a new string every frame. */
inline std::string_view elided(frame_state &frame, std::string_view text,
                               int size, float width, std::string &out) {
    frame.text->elide(text, measure_style(size), width, out);

    return out;
}

/** The character name a player is listed with, or the localized `None` while
    the player has not picked a character yet. */
std::string_view display_character_name(const play::player &player);

/** The name a player is listed with; points into the room data. */
std::string_view display_player_name(const play::player &player);

/** The area a play panel draws into, below the page header. */
rect overlay_body(const frame_state &frame);

/** Sends the typed chat line and clears it, when it may be sent. */
void send_play_chat(core::state &game, play_state &state);

/** Draws the scene image and the standing sprites. */
void draw_play_stage(core::state &game, frame_state &frame, play_state &state);

/** Draws the dialog box, the chat row and the hud. */
void draw_play_dialog(core::state &game, frame_state &frame, play_state &state);

/** Draws the voice status and the host moderation notice. */
void draw_play_status(core::state &game, frame_state &frame, play_state &state);

/** Draws the option menus and captures their rows when one opens. */
void draw_play_options(core::state &game, frame_state &frame,
                       play_state &state);

/** Draws the hud, the dialog, the voice status and the option menus. */
void draw_play_menus(core::state &game, frame_state &frame, play_state &state);

/** Draws the four panels and queues the admin modals. */
void draw_play_panels(core::state &game, frame_state &frame, play_state &state);

/** Draws the top notice stack over the panels without taking any input. */
void draw_play_notices(core::state &game, frame_state &frame,
                       play_state &state);

/** Draws the server panel with its player table. */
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
