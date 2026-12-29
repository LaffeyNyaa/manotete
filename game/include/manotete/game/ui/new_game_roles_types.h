#ifndef MANO_GAME_UI_NEW_GAME_ROLES_TYPES_H
#define MANO_GAME_UI_NEW_GAME_ROLES_TYPES_H

#include "manotete/engine/ui/rect.h"

/// Boxes and metrics shared by the role list modal's rows and footer passes.
typedef struct mano_role_modal_boxes {
    mano_rect_t content;
    mano_rect_t list_view;
    float rows_top;
    float rows_height;
    float footer_top;
    float name_width;
    float list_width;
} mano_role_modal_boxes_t;

#endif // MANO_GAME_UI_NEW_GAME_ROLES_TYPES_H
