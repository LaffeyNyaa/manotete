#ifndef MANOTETE_GAME_UI_SCRIPT_MODAL_H
#define MANOTETE_GAME_UI_SCRIPT_MODAL_H

namespace manotete::game::core {
class game;
}

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui {
struct script_state;

struct script_modal_helpers {
    /// Closes the topmost confirmation, if one is open; reports whether it
    /// closed one so an Escape handler knows the press was handled.
    static bool close_script_dialogs(script_state &state);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_MODAL_H
