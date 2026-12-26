#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_ACTIONS_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_ACTIONS_H

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The script editor's stage press and its modal dismissal, so the screen's
/// frame function only decides when either runs.
struct script_edit_actions {
    /// Completes the typing line on the stage first, then advances the preview.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    static void handle_stage_click(core::game &game, engine::ui::frame &frame);

    /// Closes the topmost modal, if one is open.
    /// @param game Game services supplying state, settings and engine handles.
    static void close_modal(core::game &game);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_ACTIONS_H
