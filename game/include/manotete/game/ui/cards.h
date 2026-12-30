#ifndef MANO_GAME_UI_CARDS_H
#define MANO_GAME_UI_CARDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/cards_types.h"

/// Default card grid metrics shared by character and map lists.
#define MANO_DEFAULT_CARD_GRID_STYLE {162.0F, 242.0F, 12.0F}

/// Measures a wrapped grid of `count` cards plus an optional plus card.
/// @param area Available box; only its width matters.
/// @param count Number of cards.
/// @param plus Whether a plus card follows the last card.
/// @param style Card size and gap.
/// @return Columns, rows and total height in dp.
mano_card_grid_layout_t
mano_cards_measure_grid(mano_rect_t area, size_t count, bool plus,
                        const mano_card_grid_style_t *style);

/// Draws the deletion confirmation dialog for a card.
mano_card_dialog_action_t mano_cards_draw_delete_modal(mano_frame_t *frame,
                                                       float opacity,
                                                       bool interactive,
                                                       const char *text,
                                                       size_t text_size);

/// Draws the dialog of an import that is waiting for its answer.
mano_card_dialog_action_t mano_cards_draw_package_modal(
    mano_frame_t *frame, float opacity, bool interactive, const char *title,
    size_t title_size, const char *text, size_t text_size, const char *confirm,
    size_t confirm_size, bool cancel, bool danger);

/// Draws a one-button message dialog.
mano_card_dialog_action_t mano_cards_draw_message_modal(
    mano_frame_t *frame, float opacity, bool interactive, const char *title,
    size_t title_size, const char *text, size_t text_size);

#endif // MANO_GAME_UI_CARDS_H
