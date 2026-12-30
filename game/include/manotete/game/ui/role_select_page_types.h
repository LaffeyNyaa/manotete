#ifndef MANO_GAME_UI_ROLE_SELECT_PAGE_TYPES_H
#define MANO_GAME_UI_ROLE_SELECT_PAGE_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/net/roles_types.h"
#include "manotete/game/ui/role_grid_cache.h"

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

#endif // MANO_GAME_UI_ROLE_SELECT_PAGE_TYPES_H
