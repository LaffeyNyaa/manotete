#ifndef MANO_GAME_UI_ROLE_SELECT_PAGE_H
#define MANO_GAME_UI_ROLE_SELECT_PAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/net/roles_types.h"
#include "manotete/game/ui/role_grid_cache.h"

#define MANO_ROLE_SUMMARY_GAP 14.0F
#define MANO_ROLE_SUMMARY_LINE 26.0F
#define MANO_ROLE_SUMMARY_SPACING 24.0F
#define MANO_ROLE_SCROLL_GAP 16.0F
#define MANO_ROLE_SCROLL_PADDING 16.0F
#define MANO_ROLE_SCROLL_RADIUS 12.0F
#define MANO_ROLE_CARD_WIDTH 160.0F
#define MANO_ROLE_CARD_HEIGHT 240.0F
#define MANO_ROLE_CARD_MARGIN 12.0F
#define MANO_ROLE_EMPTY_GAP 24.0F
#define MANO_ROLE_OBSERVER_BUTTON_HEIGHT 46.0F
#define MANO_ROLE_OBSERVER_BUTTON_GAP 12.0F

/// The outer page box and the inner scroll viewport of the role picker.
typedef struct mano_role_select_boxes {
    mano_rect_t scroll;
    mano_rect_t body;
} mano_role_select_boxes_t;

/// Actions the screen host wires to the live session when a role is claimed or
/// the observer button is pressed.
typedef struct mano_role_select_actions {
    void (*claim)(void *user, const mano_playable_role_t *role);
    bool (*observe)(void *user);
    void *user;
} mano_role_select_actions_t;

/// Draws the room name, map name and player count line above the grid.
void mano_role_select_page_draw_summary(mano_frame_t *frame,
                                        const char *room_name,
                                        const char *map_name, unsigned present,
                                        unsigned limit, mano_point_t at);

/// Draws the role grid followed by the observer button.
/// @param game Game supplying the renderer and screen transition.
/// @param cache Cache holding the card descriptors for `roles`.
/// @param roles Borrowed role catalog.
/// @param actions Callbacks taking the claim or observer action.
/// @param leaving True while the screen is fading out.
void mano_role_select_page_draw_cards(mano_game_t *game, mano_frame_t *frame,
                                      mano_role_grid_cache_t *cache,
                                      const mano_playable_role_list_t *roles,
                                      const mano_role_select_boxes_t *boxes,
                                      const mano_role_select_actions_t *actions,
                                      bool leaving);

/// Draws the role grid alone inside the scroll region.
void mano_role_select_page_draw_grid(mano_game_t *game, mano_frame_t *frame,
                                     mano_role_grid_cache_t *cache,
                                     const mano_playable_role_list_t *roles,
                                     const mano_role_select_boxes_t *boxes,
                                     const mano_role_select_actions_t *actions);

/// Draws the bottom-right `Enter as Observer` button.
void mano_role_select_page_draw_observer_button(
    mano_game_t *game, mano_frame_t *frame,
    const mano_role_select_boxes_t *boxes,
    const mano_role_select_actions_t *actions, bool leaving);

#endif // MANO_GAME_UI_ROLE_SELECT_PAGE_H
