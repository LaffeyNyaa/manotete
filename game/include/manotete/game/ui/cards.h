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

/// Measures a card grid inside the scrolling region `scroll` in two passes:
/// the first checks whether the grid overflows, and when it does the second
/// measures again at the width the region keeps after yielding the 10 dp
/// scrollbar gutter. `horizontal_inset` is the padding on each side.
mano_card_grid_fit_t
mano_cards_fit_scrolled_grid(mano_rect_t scroll, float horizontal_inset,
                             size_t count, bool plus,
                             const mano_card_grid_style_t *style);

/// @return A zeroed card view with `name_tint` set to body text and the image
/// fit set to cover, so a producer only overrides what its card shows.
mano_card_view_t mano_card_view_defaults(void);

/// @param left First key bytes, or NULL.
/// @param left_size Byte count of `left`.
/// @param right Second key bytes, or NULL.
/// @param right_size Byte count of `right`.
/// @return True when both name the same non-empty key.
bool mano_cards_key_equal(const char *left, size_t left_size, const char *right,
                          size_t right_size);

/// @param card Card to identify.
/// @param buffer Scratch space for the placeholder of a card with neither key
/// nor name.
/// @param capacity Byte capacity of `buffer`.
/// @param index Slot of `card` in its grid, named by the placeholder.
/// @param out_size Receives the byte count of the returned identity.
/// @return The borrowed identity a list tracks `card` by across reordering:
/// its `key` when present, else its `name`, else a placeholder for `index`
/// written into `buffer`.
const char *mano_cards_identity(const mano_card_view_t *card, char *buffer,
                                size_t capacity, size_t index,
                                size_t *out_size);

/// Progress of a card timer over `duration` seconds, clamped and eased with a
/// smoothstep so a fade or a scale starts and settles gently; a zero or
/// negative `duration` reports finished.
float mano_cards_transition(float elapsed, float duration);

/// @param from Box the card moves from.
/// @param to Box the card lands on, possibly a different size.
/// @param progress Linear share of the move in `[0, 1]`, clamped.
/// @return The box `progress` of the way from `from` to `to`, eased by a
/// smoothstep so the card eases in and settles at both ends.
mano_rect_t mano_cards_glide_box(mano_rect_t from, mano_rect_t to,
                                 float progress);

/// @param box Box to scale.
/// @param scale Factor applied to both sides, clamped at zero.
/// @return `box` scaled about its center, so a card can appear or vanish with
/// a slight growth or shrink while its center stays put.
mano_rect_t mano_cards_scale_box(mano_rect_t box, float scale);

/// @return The box the loading caption occupies inside the content `area`.
mano_rect_t mano_cards_loading_box(mano_rect_t area, float line_height);

/// Draws the localized loading caption centered at the top of the content
/// `area`, inside the space the scrollbar gutter may later shorten.
void mano_cards_draw_loading(mano_frame_t *frame, mano_rect_t area);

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
