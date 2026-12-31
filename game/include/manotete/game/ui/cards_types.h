#ifndef MANO_GAME_UI_CARDS_TYPES_H
#define MANO_GAME_UI_CARDS_TYPES_H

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

/// Zeroed card view with the common defaults; producers must still set
/// `name_tint` (for example `mano_theme_body_text`), because a zero alpha
/// name bar paints the name invisible. `mano_card_view_defaults()` fills it
/// in at run time.
#define MANO_CARD_VIEW_INIT                                                    \
    {.image = MANO_TEXTURE_NONE, .fit = MANO_CARD_FIT_COVER}

/// One card shown in a wrapped card grid. `name_tint` carries the name's
/// idle color and must be opaque, usually `mano_theme_body_text`; selected
/// cards ease it to the hover color in the drawer. `key` is an optional
/// stable identity borrowed for the frame, which a list that animates card
/// positions tracks the card by; NULL falls back to `name`.
typedef struct mano_card_view {
    const char *name;
    size_t name_size;
    const char *key;
    size_t key_size;
    mano_texture_id_t image;
    float image_aspect;
    mano_card_fit_t fit;
    mano_color_t name_tint;
    bool selected;
    bool disabled;
    bool deletable;
} mano_card_view_t;

/// The size and spacing of cards in a grid.
typedef struct mano_card_grid_style {
    float width;
    float height;
    float gap;
} mano_card_grid_style_t;

/// What one frame of a card grid produced. Index fields are meaningful only
/// when their matching `has_` flag is true.
typedef struct mano_card_grid_result {
    bool has_pressed;
    size_t pressed;
    bool has_deleted;
    size_t deleted;
    bool plus_pressed;
    bool has_moved_from;
    size_t moved_from;
    bool has_moved_to;
    size_t moved_to;
} mano_card_grid_result_t;

/// The column, row and height a card grid occupies.
typedef struct mano_card_grid_layout {
    size_t columns;
    size_t rows;
    float height;
} mano_card_grid_layout_t;

/// The width and wrapped layout a card grid takes inside a scrolling region.
typedef struct mano_card_grid_fit {
    float width;
    mano_card_grid_layout_t layout;
} mano_card_grid_fit_t;

/// Which button completed a card dialog's footer.
typedef enum mano_card_dialog_action {
    MANO_CARD_DIALOG_ACTION_NONE = 0,
    MANO_CARD_DIALOG_ACTION_CONFIRM,
    MANO_CARD_DIALOG_ACTION_CANCEL
} mano_card_dialog_action_t;

#endif // MANO_GAME_UI_CARDS_TYPES_H
