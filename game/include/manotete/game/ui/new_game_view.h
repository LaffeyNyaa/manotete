#ifndef MANOTETE_GAME_UI_NEW_GAME_VIEW_H
#define MANOTETE_GAME_UI_NEW_GAME_VIEW_H

#include <memory>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// Derived readiness and selection flags of the new-game page; bundled so
/// adjacent booleans cannot trade places at a call site.
struct new_game_page_flags {
    bool modal_open = false;
    bool assets_ready = false;
    bool map_selected = false;
    bool map_has_scenes = false;
    bool ready = false;
    float reveal = 0.0F;
};

/// Orchestrates the new-game page and composes its form, map picker and footer.
class new_game_view {
  public:
    new_game_view();
    ~new_game_view();
    new_game_view(const new_game_view &) = delete;
    new_game_view &operator=(const new_game_view &) = delete;
    new_game_view(new_game_view &&) = delete;
    new_game_view &operator=(new_game_view &&) = delete;

    /// Draws the whole new-game screen, including its role and online modals.
    /// @param game Game whose frame, lobby state and new-game state are used.
    /// @throws std::bad_alloc when the view state or a container grows.
    static void draw(core::game &game);

  private:
    static void handle_escape(engine::ui::frame &frame, core::game &game,
                              new_game_state &state);

    static void draw_page(engine::ui::frame &frame, core::game &game,
                          new_game_state &state, const voice_row_state &rows,
                          const new_game_page_flags &flags);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_VIEW_H
