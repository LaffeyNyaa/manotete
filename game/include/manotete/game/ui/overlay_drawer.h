#ifndef MANOTETE_GAME_UI_OVERLAY_DRAWER_H
#define MANOTETE_GAME_UI_OVERLAY_DRAWER_H

#include <stdexcept>

#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state.h"

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The hud readout, the busy progress dialog and the error dialog the game
/// draws over every screen, all from the one overlay state.
struct overlay_drawer {
    /// @throws std::bad_alloc when the fps label is formatted.
    static void draw_hud(core::game &game, overlay_state &state);

    /// @throws std::bad_alloc when the dialog measures or allocates its text.
    static void draw_busy(core::game &game, overlay_state &state);

    /// @throws std::bad_alloc when the dialog measures or allocates its text.
    static void draw_error(core::game &game, overlay_state &state,
                           bool interactive);

    static void draw_error_text(engine::ui::frame &frame,
                                const overlay_state &state,
                                const engine::ui::rect &content,
                                engine::ui::text_style &style,
                                float &text_width, float &text_height,
                                float alpha);

    static void draw_error_button(core::game &game, engine::ui::frame &frame,
                                  const engine::ui::rect &content,
                                  bool interactive, float alpha);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_OVERLAY_DRAWER_H
