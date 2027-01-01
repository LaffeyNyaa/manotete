#ifndef MANO_GAME_UI_ROLE_SELECT_H
#define MANO_GAME_UI_ROLE_SELECT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/role_select_page.h"

typedef struct mano_game mano_game_t;

/// The room metadata and session state the role picker shows above its cards.
typedef struct mano_role_select_room_info {
    const char *room_name;
    const char *map_name;
    unsigned present;
    unsigned limit;

    /// True while the session is already entering the room or playing, so the
    /// picker stops taking input.
    bool leaving;
} mano_role_select_room_info_t;

/// Draws the standalone character selection screen, including the room summary,
/// role cards and the observer button.
/// @param game Game supplying the frame and screen router.
/// @param info Borrowed room metadata read from the live session.
/// @param cache Role grid cache owned by the caller.
/// @param roles Borrowed role catalog to draw.
/// @param actions Session actions wired by the screen host.
void mano_role_select_draw(const mano_game_t *game,
                           const mano_role_select_room_info_t *info,
                           const mano_role_grid_cache_t *cache,
                           const mano_playable_role_list_t *roles,
                           const mano_role_select_actions_t *actions);

/// @return The scroll and body boxes of the role selection page.
mano_role_select_boxes_t
mano_role_select_measure_boxes(const mano_frame_t *frame);

#endif // MANO_GAME_UI_ROLE_SELECT_H
