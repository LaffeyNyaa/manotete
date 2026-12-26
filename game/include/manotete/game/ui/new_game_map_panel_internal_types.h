#ifndef MANOTETE_GAME_UI_NEW_GAME_MAP_PANEL_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_MAP_PANEL_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::game::ui {
struct map_grid {
    std::size_t columns = 1;
    float height = 0.0F;
};

/// What a map grid is asked to fit: how many cards and in how wide a band.
struct map_grid_request {
    std::size_t count = 0;
    float width = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_MAP_PANEL_INTERNAL_TYPES_H
