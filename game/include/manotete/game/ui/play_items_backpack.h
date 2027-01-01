#ifndef MANO_GAME_UI_PLAY_ITEMS_BACKPACK_H
#define MANO_GAME_UI_PLAY_ITEMS_BACKPACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/play_items_backpack_helpers.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_room_driver mano_play_room_driver_t;

/// Closes the backpack and clears its selection and strip animation.
void mano_play_items_backpack_close(mano_play_items_backpack_state_t *state);

/// Closes only the Give target window, leaving the backpack open.
void mano_play_items_backpack_close_give(
    mano_play_items_backpack_state_t *state);

/// Resolves the selected item id to a slot in the held list.
size_t mano_play_items_backpack_resolve_selected(
    mano_play_items_backpack_state_t *state,
    const struct mano_item_definition *items, size_t item_count,
    const size_t *held, size_t held_count);

/// Finds `target` in `held` and returns its slot.
size_t
mano_play_items_backpack_shown_slot(mano_play_items_backpack_state_t *state,
                                    const size_t *held, size_t held_count,
                                    size_t target);

/// Advances the detail cross-fade and swaps the shown item at full
/// transparency.
void mano_play_items_backpack_advance_detail(
    mano_play_items_backpack_state_t *state,
    mano_play_items_detail_step_t step);

/// Advances the item strip's critically damped spring.
void mano_play_items_backpack_advance_strip(
    mano_play_items_backpack_state_t *state, const mano_frame_t *frame,
    mano_rect_t strip, float content_width);

void mano_play_items_backpack_draw_detail(
    mano_play_items_backpack_state_t *state, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver,
    const struct mano_item_definition *item, mano_play_items_picture_t picture,
    mano_rect_t pane, bool ready, float opacity);

void mano_play_items_backpack_draw_give_targets(
    const mano_play_items_backpack_state_t *state, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, mano_rect_t list,
    const struct mano_play_player *const *targets, size_t target_count,
    float rows_height, bool ready, float alpha);

#endif // MANO_GAME_UI_PLAY_ITEMS_BACKPACK_H
