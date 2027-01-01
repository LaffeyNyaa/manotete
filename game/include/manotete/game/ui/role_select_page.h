#ifndef MANO_GAME_UI_ROLE_SELECT_PAGE_H
#define MANO_GAME_UI_ROLE_SELECT_PAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/net/roles_types.h"
#include "manotete/game/ui/role_grid_cache.h"
#include "manotete/game/ui/role_select_page_types.h"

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

/// Draws the room name, map name and player count line above the grid.
void mano_role_select_page_draw_summary(const mano_frame_t *frame,
                                        const char *room_name,
                                        const char *map_name, unsigned present,
                                        unsigned limit, mano_point_t at);

/// Draws the role grid followed by the observer button.
/// @param game Game supplying the renderer and screen transition.
/// @param cache Cache holding the card descriptors for `roles`.
/// @param roles Borrowed role catalog.
/// @param actions Callbacks taking the claim or observer action.
/// @param leaving True while the screen is fading out.
void mano_role_select_page_draw_cards(const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      const mano_role_grid_cache_t *cache,
                                      const mano_playable_role_list_t *roles,
                                      const mano_role_select_boxes_t *boxes,
                                      const mano_role_select_actions_t *actions,
                                      bool leaving);

/// Draws the role grid alone inside the scroll region.
void mano_role_select_page_draw_grid(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_role_grid_cache_t *cache,
                                     const mano_playable_role_list_t *roles,
                                     const mano_role_select_boxes_t *boxes,
                                     const mano_role_select_actions_t *actions);

/// Draws the bottom-right `Enter as Observer` button.
void mano_role_select_page_draw_observer_button(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_role_select_boxes_t *boxes,
    const mano_role_select_actions_t *actions, bool leaving);

#endif // MANO_GAME_UI_ROLE_SELECT_PAGE_H
