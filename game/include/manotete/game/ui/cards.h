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

/// One card shown in a wrapped card grid.
typedef struct mano_card_view {
    const char *name;
    size_t name_size;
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

/// Default card grid metrics shared by character and map lists.
#define MANO_DEFAULT_CARD_GRID_STYLE {162.0F, 242.0F, 12.0F}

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

/// Which button completed a card dialog's footer.
typedef enum mano_card_dialog_action {
    MANO_CARD_DIALOG_ACTION_NONE = 0,
    MANO_CARD_DIALOG_ACTION_CONFIRM,
    MANO_CARD_DIALOG_ACTION_CANCEL
} mano_card_dialog_action_t;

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
