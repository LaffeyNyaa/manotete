#pragma once

namespace manotete::game::ui {

/** Per-screen state that lives only while its screen is shown. */
struct settings_state {
    int tab = 0;
    int pending_tab = -1;
    float tab_fade = 1.0f;
    bool language_open = false;
    bool display_open = false;
};

} // namespace manotete::game::ui
