#ifndef MANOTETE_GAME_UI_PLAY_SHARED_H
#define MANOTETE_GAME_UI_PLAY_SHARED_H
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
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::net {
struct bot_info;
} // namespace manotete::game::net

namespace manotete::game::ui {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

/// The colors the main game adds on top of the theme.
const color play_stage_fill = engine::ui::rgb(0x08080C);

const color play_overlay_dim = engine::ui::rgb(0x000000, 0xC0);
const color play_modal_dim = engine::ui::rgb(0x000000, 0xB3);
const color play_chat_divider = engine::ui::rgb(0xFFFFFF, 0x10);

/// Longest chat line that may be sent, in code points.
inline constexpr std::size_t play_chat_max_characters = 60;

inline constexpr float bots_text_padding = 12.0F;

/// Least space a play modal keeps between its panel and every edge of the safe
/// viewport, matching the padding the pages lay out with. A phone held upright
/// is far narrower than the widths these panels were authored at, and a panel
/// that ignores the viewport puts its footer, its input or its last button off
/// screen.
inline constexpr float play_modal_margin = page_padding_y;

/// Asks for the newest history page: every real ordinal lies below it.
inline constexpr std::uint32_t bots_no_ordinal = 0xFFFFFFFFU;

/// Seconds a conversation row's fade-in takes while it appears.
inline constexpr float bots_appear_fade_seconds = 0.25F;

/// Upward distance in dp a conversation row slides while it appears.
inline constexpr float bots_appear_slide = 8.0F;

/// Total seconds a conversation row stays animating after it appeared, also
/// the age at which a pane prunes one entry's animation state.
inline constexpr float bots_appear_seconds = 0.6F;

/// Per-bot conversation copy stops growing here; older lines drop and the
/// "view more" control can fetch them again.
inline constexpr std::size_t bots_view_limit = 2000;

/// Per-second rate of the bots window's critically damped springs, both the
/// conversation pane's scroll and the appearing rows' slide, matched to the
/// stage sprites so every motion in the game settles with the same feel.
inline constexpr float bots_spring_omega =
    play::stage_motion::sprite_slide_omega;

/// How far below its final place a conversation row still sits `age` seconds
/// into its appear animation: the at-rest closed form of the stage's
/// critically damped slide, so the row eases up without an initial jump and
/// reads as settled once the pane prunes it.
float bots_appear_offset(float age);

/// The opacity a conversation row still fades in with `age` seconds into its
/// appear animation.
float bots_appear_alpha(float age);

/// Whether an open panel, modal or menu hides the hud over the scene.
bool play_chat_blocked(const play_view &state);

/// Whether a full-screen layer still covers the hud and the dialog.
bool play_layers_visible(const play_view &state);

bool play_menu_open(const play_view &state);

/// Whether a player only exists as a room presence and is never played.
bool play_room_role(const play::player &player);

/// Whether a player watches without playing a character.
bool play_observer_role(const play::player &player);

/// Whether the room lists and counts a player. The room model owns that
/// judgement, so the server panel, the kick list and the people counts can
/// never disagree about who is a member.
bool play_listed_player(const play::player &player);

/// Whether a player has a card in the present-character panel, which shows the
/// scene the listener is in: that scene's unplayed host-supplied role keeps its
/// presence card, while an observer has no character to show.
bool play_present_character(const play::room &room, const play::player &player);

/// A style that only carries the size the labels are measured with.
text_style measure_style(int size);

/// The character name a player is listed with, or the localized `None` while
/// the player has not picked a character yet.
std::string_view display_character_name(const play::player &player);

/// The name a player is listed with; points into the room data.
std::string_view display_player_name(const play::player &player);

/// The area a play panel draws into, below the page header.
rect overlay_body(const frame &frame);

struct play_shared_helpers {
    /// The face of a framed pane: the inset fill and border the computer
    /// players window's conversation and its two lists share, so every column
    /// reads as the same kind of surface instead of only the conversation being
    /// framed.
    static void draw_pane_face(frame &frame, const rect &pane, float opacity);

    /// Draws one selectable list row with its face interpolating on hover and
    /// press, the way every list row in the game does, and reports the click.
    static bool draw_row_face(frame &frame, const widget_id &id,
                              const rect &box, bool enabled, bool selected,
                              float opacity);

    /// The label shortened to `width` and cached in `out`, so a label that
    /// already fits the button is not copied into a new string every frame.
    static std::string_view elided(frame &frame, std::string_view text,
                                   int size, float width, std::string &out);

    /// Drops a closed scroll region's offset once its fade left the screen. The
    /// panels clear their `open` flag before the fade runs out, so resetting on
    /// the frame the flag drops would snap a list that is still visible back to
    /// its top and the jump reads as a glitch; waiting for the fade to reach
    /// zero moves the list while nothing of it is on screen.
    static void scroll_reset_when_hidden(frame &frame, const fade &value,
                                         bool open, widget_id id);

    /// Draws the conversation pane of the computer players window: the bot's
    /// replies as left bubbles, the messages it heard as right ones and the
    /// tool traffic and observed room events between them as centered lines.
    static void draw_conversation(frame &frame, const net::bot_info &bot,
                                  bot_window_view &view, const rect &pane,
                                  bool ready, float opacity,
                                  play::room_driver *driver);

    /// Draws the conversation pane with nothing in it: the same panel face the
    /// conversation draws with a centered hint, shown while the room has no
    /// computer player to select, so the right half never turns a bare hole.
    static void draw_conversation_empty(frame &frame, const rect &pane,
                                        float opacity);

    /// Draws a panel empty state; the history panel calls it from another
    /// translation unit.
    /// @param frame Current UI frame whose surfaces and widgets draw the panel.
    /// @param body Box the empty state occupies.
    /// @param text Localized message shown in the panel.
    /// @param opacity Fade share applied to the panel and text.
    /// @return Bottom edge of the drawn empty-state text.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static float draw_empty(frame &frame, const rect &body,
                            std::string_view text, float opacity);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SHARED_H
