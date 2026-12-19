#ifndef MANOTETE_GAME_UI_STATE_SETTINGS_H
#define MANOTETE_GAME_UI_STATE_SETTINGS_H

#include <optional>

namespace manotete::game::ui {
/// Per-screen state that lives only while its screen is shown.
struct settings_state {
    int tab = 0;
    std::optional<int> pending_tab;
    float tab_fade = 1.0F;
    bool language_open = false;
    bool display_open = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STATE_SETTINGS_H
