#include "manotete/game/ui/play_script_panel_gate.h"

namespace manotete::game::ui::detail {
bool play_script_panel_gate::ready(const fade &panel, bool open) {
    return open && panel.revealed();
}
} // namespace manotete::game::ui::detail
