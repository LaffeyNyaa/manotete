#include "manotete/game/ui/play_script_panel_gate.h"

#include "manotete/game/ui/play_shared.h"

bool mano_play_script_panel_gate_ready(const mano_fade_t *panel, bool open) {
    return open && mano_play_fade_revealed(panel);
}
