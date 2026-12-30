#ifndef MANO_GAME_UI_CARD_DIALOG_DRAWER_H
#define MANO_GAME_UI_CARD_DIALOG_DRAWER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/card_dialog_drawer_types.h"
#include "manotete/game/ui/cards.h"

/// Height needed for a centered card dialog whose body holds `text`.
float mano_card_dialog_drawer_panel_height(mano_frame_t *frame,
                                           const char *text, size_t text_size);

/// Draws the scrolling body of a card dialog below `content`.
void mano_card_dialog_drawer_draw_body(
    mano_frame_t *frame, mano_rect_t content, const char *text,
    size_t text_size, const mano_card_dialog_body_fade_t *fade);

/// Draws the pinned footer and handles Enter/Escape while `interactive`.
mano_card_dialog_action_t mano_card_dialog_drawer_draw_footer(
    mano_frame_t *frame, const mano_card_dialog_copy_t *copy,
    mano_rect_t footer, bool interactive, bool cancel, float opacity);

/// Draws the whole centered dialog: dimmed backdrop, titled panel, scrollable
/// body and pinned footer.
mano_card_dialog_action_t mano_card_dialog_drawer_draw_dialog(
    mano_frame_t *frame, float opacity, bool interactive,
    const mano_card_dialog_copy_t *copy, bool cancel);

#endif // MANO_GAME_UI_CARD_DIALOG_DRAWER_H
