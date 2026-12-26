#ifndef MANOTETE_GAME_UI_CARD_DIALOG_DRAWER_H
#define MANOTETE_GAME_UI_CARD_DIALOG_DRAWER_H

#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/cards_dialog_internal_types.h"
#include "manotete/game/ui/cards_types.h"

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui::detail {
/// Frame-drawing and state-mutating helpers for the cards dialog module.
struct card_dialog_drawer {
    /// @throws std::bad_alloc when measuring the body text allocates state.
    static float dialog_panel_height(engine::ui::frame &frame,
                                     std::string_view text);

    /// @throws std::bad_alloc when measuring or drawing allocates text state.
    static void draw_body(engine::ui::frame &frame,
                          const engine::ui::rect &content,
                          std::string_view text, const body_fade &fade);

    static card_dialog_action draw_footer(engine::ui::frame &frame,
                                          const dialog_copy &copy,
                                          const engine::ui::rect &footer,
                                          bool interactive, bool cancel,
                                          float opacity);

    static card_dialog_action draw_dialog(engine::ui::frame &frame,
                                          float opacity, bool interactive,
                                          const dialog_copy &copy, bool cancel);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_CARD_DIALOG_DRAWER_H
