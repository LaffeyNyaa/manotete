#ifndef MANOTETE_GAME_UI_CARD_DIALOG_DRAWER_H
#define MANOTETE_GAME_UI_CARD_DIALOG_DRAWER_H

#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/cards_types.h"

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui {
/// Frame-drawing and state-mutating helpers for the cards dialog module.
struct card_dialog_drawer {
    /// The separate text and control fades of the dialog body, bundled so the
    /// two adjacent floats cannot trade places at a call site.
    struct body_fade {
        float text_alpha;
        float control_opacity;
    };

    /// The dialog's three texts; bundled because swapping two of them at a
    /// call site still compiles and silently shows the wrong word.
    struct dialog_copy {
        std::string_view title;
        std::string_view text;
        std::string_view confirm;

        /// Whether the confirm button is a destructive action; only the delete
        /// confirmation sets it.
        bool danger = false;
    };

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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARD_DIALOG_DRAWER_H
