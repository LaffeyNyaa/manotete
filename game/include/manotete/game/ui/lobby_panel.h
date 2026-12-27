#ifndef MANOTETE_GAME_UI_LOBBY_PANEL_H
#define MANOTETE_GAME_UI_LOBBY_PANEL_H

#include <algorithm>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
/// Width the centered panel of the join and loading screens takes, shared so
/// both present the same measure.
inline constexpr float lobby_panel_width = 640.0F;

/// The area the centered panel sits in, below the page header.
rect lobby_center_area(const frame &frame);

/// The area inside a lobby panel border and its padding.
rect lobby_panel_content(const rect &panel, float padding);

struct lobby_panel_helpers {
    /// A lobby panel's content height and its padding; bundled because both are
    /// floats and swapping one for the other just resizes the panel wrongly.
    struct panel_measure {
        float content_height = 0.0F;
        float padding = 0.0F;
    };

    static void draw_lobby_panel(frame &frame, const rect &panel,
                                 float opacity);
};

/// Centers a lobby panel whose content takes `measure.content_height` and whose
/// padding is `measure.padding` in the page.
rect lobby_panel_box(const frame &frame,
                     const lobby_panel_helpers::panel_measure &measure);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_PANEL_H
