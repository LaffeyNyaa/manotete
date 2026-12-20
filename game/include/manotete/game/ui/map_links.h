#ifndef MANOTETE_GAME_UI_MAP_LINKS_H
#define MANOTETE_GAME_UI_MAP_LINKS_H

#include <cstddef>
#include <vector>

#include "manotete/game/data/model.h"

namespace manotete::game::ui {
/// A scene card's rectangle and its state in the current view.
struct link_card {
    float x = 0.0F;
    float y = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
    bool visible = false;
    bool ghost = false;
};

/// A pair of cards that should be joined on the current view.
struct link_request {
    std::size_t from = 0;
    std::size_t to = 1;
    bool faint = false;
};

/// A point on a link path.
struct link_anchor {
    float x = 0.0F;
    float y = 0.0F;
};

/// An axis-aligned link path. Consecutive points alternate axes.
struct link_route {
    std::vector<link_anchor> points;
    bool faint = false;
};

/// An integer-aligned two-dp-wide rectangle on the links canvas.
struct link_segment {
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    bool faint = false;
};

/// Whether two heights belong to the same storey; shared by the link
/// requests and the map canvas so both snap a scene to its floor alike.
bool same_floor(float a, float b);

/// Collects each adjacency on the open storey once, faint when off-storey.
std::vector<link_request> link_requests(const data::map &map_data,
                                        float floor_y,
                                        const std::vector<link_card> &cards);

/// Routes one adjacency directly, from the nearest facing edges.
link_route route_link(const link_card &from, const link_card &to, bool faint);

/// Routes requests on orthogonal paths with an independent trunk per row pair.
std::vector<link_route> route_links(const std::vector<link_card> &cards,
                                    const std::vector<link_request> &requests);

/// Rasterises routes into non-overlapping, merged two-dp rectangles.
std::vector<link_segment> build_segments(const std::vector<link_route> &routes);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_LINKS_H
