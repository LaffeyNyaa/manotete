#ifndef MANO_GAME_UI_SETTINGS_H
#define MANO_GAME_UI_SETTINGS_H

#include <stdbool.h>

#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/screen_host.h"

/// Per-screen state that lives only while the settings screen is shown.
struct mano_settings_state {
    int tab;
    bool has_pending_tab;
    int pending_tab;
    float tab_fade;
    mano_dropdown_state_t language_dropdown;
    mano_dropdown_state_t display_dropdown;
};

typedef struct mano_settings_state mano_settings_state_t;

/// Draws the settings page's header, tab strip and visible tab.
void mano_screen_host_draw_settings(const mano_screen_host_t *host);

#endif // MANO_GAME_UI_SETTINGS_H
