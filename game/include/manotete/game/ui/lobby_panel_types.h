#ifndef MANOTETE_GAME_UI_LOBBY_PANEL_TYPES_H
#define MANOTETE_GAME_UI_LOBBY_PANEL_TYPES_H

namespace manotete::game::ui {
/// A lobby panel's content height and its padding; bundled because both are
/// floats and swapping one for the other just resizes the panel wrongly.
struct panel_measure {
    float content_height = 0.0F;
    float padding = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_PANEL_TYPES_H
