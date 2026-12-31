#ifndef MANO_GAME_UI_CARD_GRID_DRAWER_TYPES_H
#define MANO_GAME_UI_CARD_GRID_DRAWER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/cards.h"

/// The widgets of one card that keep their own hover and press state.
typedef enum mano_card_widget {
    MANO_CARD_WIDGET_BODY = 0,
    MANO_CARD_WIDGET_DELETE,
    MANO_CARD_WIDGET_PLUS,
    MANO_CARD_WIDGET_COUNT
} mano_card_widget_t;

/// Reordering drag state shared by card grids and draggable lists. Its `slots`
/// array holds one animated box per item while a drag runs.
typedef struct mano_reorder_list_view {
    bool dragging;
    bool moved;
    bool touch_drag;
    size_t dragged;
    size_t drop;
    float press_x;
    float press_y;
    mano_rect_t *slots;
    size_t slot_count;
} mano_reorder_list_view_t;

/// One card's animated placement in a grid that fades cards in and out and
/// glides them between slots. It owns `key`, the stable identity of its entry,
/// and the widget ids keyed by that identity so hover and press state follows
/// the card rather than its grid position.
typedef struct mano_card_motion {
    char *key;
    size_t key_size;
    mano_widget_id_t body_id;
    mano_widget_id_t delete_id;
    mano_rect_t box;
    mano_rect_t from;
    mano_rect_t target;
    float glide;
    float appear;
} mano_card_motion_t;

/// The per-card motion of an animated card grid: one entry per card in grid
/// order, followed by the add card when present. `fresh` marks a list that was
/// just reset, whose first cards appear settled instead of fading in.
typedef struct mano_card_motion_list {
    mano_card_motion_t *items;
    size_t count;
    bool fresh;
} mano_card_motion_list_t;

#endif // MANO_GAME_UI_CARD_GRID_DRAWER_TYPES_H
