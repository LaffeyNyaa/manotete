#ifndef MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_GATE_H
#define MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_GATE_H

#include "manotete/game/ui/fade.h"

namespace manotete::game::ui::detail {
/// The readiness check the add and delete dialogs and the script window share,
/// so its one definition keeps the controls of all three gated alike.
class play_script_panel_gate {
  public:
    /// Whether the panel is fully open and settled, so its controls may react.
    /// @param panel Read-only fade borrowed for the call.
    /// @param open True while the dialog or overlay is open.
    /// @return True while the panel is open and fully revealed.
    static bool ready(const fade &panel, bool open);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_GATE_H
