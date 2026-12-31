#ifndef MANO_GAME_UI_CARD_GRID_DRAWER_H
#define MANO_GAME_UI_CARD_GRID_DRAWER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/card_grid_drawer_types.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/cards.h"

/// Releases the animated slots of `view` and zeroes it.
void mano_reorder_list_reset(mano_reorder_list_view_t *view);

/// @return True while a drag is in progress.
bool mano_reorder_list_active(const mano_reorder_list_view_t *view);

/// @return The index of the card being dragged.
size_t mano_reorder_list_dragged(const mano_reorder_list_view_t *view);

/// The box the dragged slot follows the pointer at `at` in.
mano_rect_t mano_reorder_list_box(const mano_reorder_list_view_t *view,
                                  mano_rect_t size, mano_point_t at);

/// The slot `index` occupies while the drag hovers `drop`.
size_t mano_reorder_list_slot(const mano_reorder_list_view_t *view,
                              size_t index);

/// Starts dragging the slot `index` that the pointer pressed at `at`.
void mano_reorder_list_begin(mano_reorder_list_view_t *view, size_t index,
                             mano_point_t at, mano_rect_t slot);

/// Starts a touch drag: the slot centers under the finger.
void mano_reorder_list_begin_touch(mano_reorder_list_view_t *view, size_t index,
                                   mano_rect_t slot);

/// Marks `slot` as the place the pointer hovers while dragging.
void mano_reorder_list_hover(mano_reorder_list_view_t *view, size_t slot);

/// Advances the drawn boxes toward the slots the drag assigns.
void mano_reorder_list_animate(mano_reorder_list_view_t *view, float delta,
                               const mano_rect_t *cells, size_t count);

/// Ends the drag; reports the slot that was clicked when nothing moved.
/// @return True and the clicked index when a click completed, false otherwise.
bool mano_reorder_list_end(mano_reorder_list_view_t *view, size_t *clicked);

/// Releases the motion entries of `list` and zeroes it, marking the next sync
/// as the list's first so its cards start settled instead of fading in.
void mano_card_motion_list_reset(mano_card_motion_list_t *list);

/// Rebuilds `list` for the frame's `cards` followed, when `plus_label` is
/// non-empty, by the add card. `family` names the widget keys, so a card's
/// hover and press state stays keyed by its entry instead of its slot. A card
/// present last sync keeps its entry, box and timers, a card whose slot moved
/// glides from where it was drawn, and a card seen for the first time fades in
/// unless the list was just reset. `area` is the grid laid out at the origin
/// and `columns` its column count. On allocation failure the list is emptied
/// and the caller falls back to plain slots.
void mano_card_motion_list_sync(mano_card_motion_list_t *list,
                                const mano_card_view_t *cards, size_t count,
                                const char *plus_label, size_t plus_size,
                                const char *family, size_t family_size,
                                mano_rect_t area, size_t columns,
                                const mano_card_grid_style_t *style);

/// Advances every glide and fade timer of `list` by `delta` seconds and moves
/// each card's box to where its eased timers put it.
void mano_card_motion_list_advance(mano_card_motion_list_t *list, float delta);

/// @return The entry for grid slot `index`, or NULL when `list` has none.
const mano_card_motion_t *
mano_card_motion_list_at(const mano_card_motion_list_t *list, size_t index);

/// @return The fade share of `item`: 0 when it just appeared, 1 once settled.
float mano_card_motion_alpha(const mano_card_motion_t *item);

/// @return True once `item` stopped gliding and fading, so it may take input.
bool mano_card_motion_settled(const mano_card_motion_t *item);

/// @return The slight scale of `item` while it fades in, easing up to 1.
float mano_card_motion_scale(const mano_card_motion_t *item);

/// Keys one card widget by family and index without building a name string.
mano_widget_id_t mano_card_grid_drawer_widget_key(const char *family,
                                                  size_t family_size,
                                                  size_t index,
                                                  mano_card_widget_t part);

/// The box the card at `index` occupies inside a grid laid out over `area`.
mano_rect_t
mano_card_grid_drawer_card_slot(mano_rect_t area, size_t index, size_t columns,
                                const mano_card_grid_style_t *style);

/// Paints one card through the shared card surface from one geometry.
void mano_card_grid_drawer_draw_card_frame(mano_frame_t *frame,
                                           const mano_card_geometry_t *geometry,
                                           const mano_card_view_t *card,
                                           mano_widget_state_t *state,
                                           float opacity, bool plus);

/// Tracks which slot the pointer hovers while a card is dragged, then
/// animates the remaining cards into their new places.
void mano_card_grid_drawer_sync_drag_slots(mano_frame_t *frame, size_t count,
                                           mano_reorder_list_view_t *reorder,
                                           mano_rect_t area,
                                           const mano_card_grid_style_t *style,
                                           size_t columns, bool dragging,
                                           bool has_dragged, size_t dragged);

/// Routes the delete cross's press so a release over it deletes the card.
void mano_card_grid_drawer_handle_delete_press(mano_frame_t *frame,
                                               mano_widget_id_t delete_id,
                                               bool over_delete, bool dragging,
                                               size_t index,
                                               mano_card_grid_result_t *result);

/// Draws one card of the grid and routes its press, release and long press.
void mano_card_grid_drawer_draw_grid_card(
    mano_frame_t *frame, const char *family, size_t family_size, size_t index,
    const mano_card_view_t *card, mano_rect_t box,
    mano_reorder_list_view_t *reorder, bool dragging, bool *touch_started,
    mano_card_grid_result_t *result, float opacity);

/// Draws a card at `box` under explicit widget ids, so an animated list keys
/// a card's hover and press state by its entry instead of its grid position.
/// `input_allowed` false paints it inert while it moves or fades; a completed
/// press or delete cross reports `index`.
void mano_card_grid_drawer_draw_keyed_card(
    mano_frame_t *frame, const mano_card_view_t *card, mano_rect_t box,
    mano_widget_id_t body_id, mano_widget_id_t delete_id, bool input_allowed,
    size_t index, mano_card_grid_result_t *result, float opacity);

/// Draws the add card, which always sits after the last card.
void mano_card_grid_drawer_draw_plus_card(
    mano_frame_t *frame, const char *family, size_t family_size,
    mano_rect_t area, size_t count, size_t columns,
    const mano_card_grid_style_t *style, const char *plus_label,
    size_t plus_label_size, bool dragging, mano_card_grid_result_t *result,
    float opacity);

/// Draws the add card at an explicit `box`, so an animated grid can glide it
/// between slots; `input_allowed` false keeps it inert while it moves.
void mano_card_grid_drawer_draw_plus_card_in(
    mano_frame_t *frame, const char *family, size_t family_size,
    mano_rect_t box, const char *plus_label, size_t plus_label_size,
    bool dragging, bool input_allowed, mano_card_grid_result_t *result,
    float opacity);

/// Paints a card whose deletion was confirmed and that is fading out: face and
/// name bar only, with no widget state, delete cross or input. `card` is
/// borrowed and must still name a live texture.
void mano_card_grid_drawer_draw_ghost_card(mano_frame_t *frame,
                                           const mano_card_view_t *card,
                                           mano_rect_t box, float opacity);

/// Draws the held card last, above the remaining rows, at the pointer.
void mano_card_grid_drawer_draw_dragged_card(
    mano_frame_t *frame, const char *family, size_t family_size,
    const mano_card_view_t *card, size_t index,
    mano_reorder_list_view_t *reorder, const mano_card_grid_style_t *style,
    float opacity);

/// A drag that ended over a card reports the move; one released without
/// moving reports the card it started on.
void mano_card_grid_drawer_apply_drop_result(mano_reorder_list_view_t *reorder,
                                             size_t card_count,
                                             mano_card_grid_result_t *result);

/// Draws a wrapped grid of cards followed by an optional plus card.
/// @param family Stable widget-key family name.
/// @param cards Borrowed card array.
/// @param plus_label Borrowed add-card label; empty leaves the plus card out.
/// @param reorder Optional reordering state; NULL turns body presses into
/// clicks instead of drags.
mano_card_grid_result_t
mano_cards_draw_grid(mano_frame_t *frame, const char *family,
                     size_t family_size, mano_rect_t area,
                     const mano_card_view_t *cards, size_t count,
                     const char *plus_label, size_t plus_label_size,
                     const mano_card_grid_style_t *style,
                     mano_reorder_list_view_t *reorder, float opacity);

#endif // MANO_GAME_UI_CARD_GRID_DRAWER_H
