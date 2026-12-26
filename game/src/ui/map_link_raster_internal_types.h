#ifndef MANOTETE_GAME_UI_MAP_LINK_RASTER_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MAP_LINK_RASTER_INTERNAL_TYPES_H

namespace manotete::game::ui {
/// A half-open integer interval on one axis.
struct span {
    int begin = 0;
    int end = 0;
};

/// A two-dp axis-aligned leg as a half-open integer rectangle.
struct leg_rect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    bool faint = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_LINK_RASTER_INTERNAL_TYPES_H
