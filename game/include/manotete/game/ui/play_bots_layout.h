#ifndef MANOTETE_GAME_UI_PLAY_BOTS_LAYOUT_H
#define MANOTETE_GAME_UI_PLAY_BOTS_LAYOUT_H

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/play_shared.h"

/** The bots windows share one body layout: both start their body under the
    title bar's accent line and keep the same footer gap, so their frames line
    up with the conversation pane. The list, the add window and the footer all
    measure against these, which is why they sit in one place. */
namespace manotete::game::ui {
inline constexpr float bots_pane_gap = 16.0F;
inline constexpr float bots_row_gap = 4.0F;
inline constexpr float bots_footer_gap = 16.0F;

/** The gap under the title bar's accent line before the window body starts, so
    neither the list frame nor the conversation pane touches that line. */
inline constexpr float bots_window_top_gap = 14.0F;

/** The list frame's inner padding on every side, taken from the conversation
    pane's content inset so both columns start their lines on the same top edge
    and a row never touches the frame; the last row still clears the pane
    bottom when the list scrolls to its end. */
inline constexpr float bots_list_padding = bots_text_padding;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_BOTS_LAYOUT_H
