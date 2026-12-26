#ifndef MANOTETE_GAME_UI_NEW_GAME_ROLES_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_ROLES_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// Boxes and metrics shared by the role list modal's rows and footer passes.
struct role_modal_boxes {
    engine::ui::rect content;
    engine::ui::rect list_view;
    float rows_top = 0.0F;
    float rows_height = 0.0F;
    float footer_top = 0.0F;
    float name_width = 0.0F;
    float list_width = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ROLES_TYPES_H
