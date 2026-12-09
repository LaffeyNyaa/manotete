#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::net {
struct bot_info;
} // namespace manotete::game::net

namespace manotete::game::ui {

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

/** The inner padding of the computer players window panes. */
inline constexpr float bots_text_padding = 12.0f;

/** The face of a framed pane: the inset fill and border the computer players
    window's conversation and its two lists share, so every column reads as the
    same kind of surface instead of only the conversation being framed. */
inline void draw_pane_face(frame_state &frame, const rect &pane,
                           float opacity) {
    const engine::ui::corners radius{engine::ui::theme::card_radius};

    frame.draw->fill_rounded(
        pane, engine::ui::theme::control.scaled_alpha(opacity), radius);

    frame.draw->stroke(pane, engine::ui::theme::border.scaled_alpha(opacity),
                       radius, engine::ui::theme::stroke);
}

/** Draws one selectable list row with its face interpolating on hover and
    press, the way every list row in the game does, and reports the click. */
inline bool draw_row_face(frame_state &frame, const widget_id &id,
                          const rect &box, bool enabled, bool selected,
                          float opacity) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed = engine::ui::pressable(frame, id, box, widget, enabled);

    engine::ui::color face =
        selected
            ? engine::ui::theme::control_hover
            : engine::ui::mix(engine::ui::theme::control,
                              engine::ui::theme::control_hover, widget.hover);

    face =
        engine::ui::mix(face, engine::ui::theme::control_press, widget.press);

    const engine::ui::corners radius{engine::ui::theme::control_radius};

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);

    frame.draw->stroke(
        box,
        (selected
             ? engine::ui::theme::accent
             : engine::ui::mix(engine::ui::theme::border,
                               engine::ui::theme::border_hover, widget.hover))
            .scaled_alpha(opacity),
        radius, engine::ui::theme::stroke);

    return pressed;
}

/** Asks for the newest history page: every real ordinal lies below it. */
inline constexpr std::uint32_t bots_no_ordinal = 0xFFFFFFFFu;

/** Seconds a conversation row's fade-in takes while it appears. */
inline constexpr float bots_appear_fade_seconds = 0.25f;

/** Upward distance in dp a conversation row slides while it appears. */
inline constexpr float bots_appear_slide = 8.0f;

/** Total seconds a conversation row stays animating after it appeared, also
    the age at which a pane prunes one entry's animation state. */
inline constexpr float bots_appear_seconds = 0.6f;

/** Per-second rate of the bots window's critically damped springs, both the
    conversation pane's scroll and the appearing rows' slide, matched to the
    stage sprites so every motion in the game settles with the same feel. */
inline constexpr float bots_spring_omega =
    play::stage_motion::sprite_slide_omega;

/** How far below its final place a conversation row still sits `age` seconds
    into its appear animation: the at-rest closed form of the stage's
    critically damped slide, so the row eases up without an initial jump and
    reads as settled once the pane prunes it. */
inline float bots_appear_offset(float age) {
    if (age >= bots_appear_seconds) {
        return 0.0f;
    }

    const float decay = std::exp(-bots_spring_omega * age);

    return bots_appear_slide * (1.0f + bots_spring_omega * age) * decay;
}

/** The opacity a conversation row still fades in with `age` seconds into its
    appear animation. */
inline float bots_appear_alpha(float age) {
    return std::min(1.0f, age / bots_appear_fade_seconds);
}

/** Whether an open panel, modal or menu hides the hud over the scene. */
inline bool play_chat_blocked(const play_state &state) {
    return play::any_play_layer_open(state);
}

/** Whether a full-screen layer still covers the hud and the dialog. */
inline bool play_layers_visible(const play_state &state) {
    return play::any_play_layer_visible(state);
}

/** Whether one of the option menus is open. */
inline bool play_menu_open(const play_state &state) {
    return play::any_play_layer_open(state, play::play_layer_kind::Menu);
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

/** Draws the broadcast modal while it fades; its confirm sends one map-wide
    announcement as the logged-in admin. */
void draw_broadcast_modal(core::state &game, frame_state &frame,
                          play_state &state, bool open);

/** Draws the computer players window while it fades; it lists the room's bots
    with the conversation of the selected one. */
void draw_bots_window(core::state &game, frame_state &frame, play_state &state,
                      bool open);

/** Draws the add computer player window while it fades; it offers the roles
    the room runs with, or the characters of this machine's library. */
void draw_bots_add_window(core::state &game, frame_state &frame,
                          play_state &state, bool open);

/** Draws the host admin's play-script window while it fades: the room's added
    scripts on the left and the selected one's details and Play control on the
    right. */
void draw_play_script_window(core::state &game, frame_state &frame,
                             play_state &state, bool open);

/** Draws the add script dialog while it fades; it picks one script of the host
    library and adds it to the room. */
void draw_script_add_modal(core::state &game, frame_state &frame,
                           play_state &state, bool open);

/** Draws the delete script dialog while it fades. */
void draw_script_delete_modal(core::state &game, frame_state &frame,
                              play_state &state, bool open);

/** Draws the conversation pane of the computer players window: the bot's
    replies as left bubbles, the messages it heard as right ones and the tool
    traffic and observed room events between them as centered lines. */
void draw_conversation(frame_state &frame, const net::bot_info &bot,
                       bot_window_view &view, const rect &pane, bool ready,
                       float opacity, play::driver *driver);

/** Draws the conversation pane with nothing in it: the same panel face the
    conversation draws with a centered hint, shown while the room has no
    computer player to select, so the right half never turns a bare hole. */
void draw_conversation_empty(frame_state &frame, const rect &pane,
                             float opacity);

} // namespace manotete::game::ui
