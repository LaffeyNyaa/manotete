#ifndef MANOTETE_GAME_UI_NEW_GAME_ROLES_H
#define MANOTETE_GAME_UI_NEW_GAME_ROLES_H

#include <cstddef>
#include <optional>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/state.h"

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

struct new_game_roles_helpers {
    /// Starts fading out the role add dialog; its state is released once the
    /// fade ends.
    static void close_role_add_modal(new_game_state &state);

    /// Draws the role add dialog above the role list while it is open or still
    /// fading out.
    static void draw_role_add_modal(engine::ui::frame &frame, core::game &game,
                                    new_game_state &state);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ROLES_H
