#ifndef MANO_GAME_UI_PLAY_SCRIPT_PANEL_GATE_H
#define MANO_GAME_UI_PLAY_SCRIPT_PANEL_GATE_H

#include <stdbool.h>

#include "manotete/game/ui/fade.h"

/// Whether the panel is fully open and settled, so its controls may react.
bool mano_play_script_panel_gate_ready(const mano_fade_t *panel, bool open);

#endif // MANO_GAME_UI_PLAY_SCRIPT_PANEL_GATE_H
