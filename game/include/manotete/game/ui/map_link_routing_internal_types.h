#ifndef MANOTETE_GAME_UI_MAP_LINK_ROUTING_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MAP_LINK_ROUTING_INTERNAL_TYPES_H

#include <cstddef>
#include <map>
#include <utility>
#include <vector>

namespace manotete::game::ui {
/// One visual row of cards, as the union-find node that merges cards sharing a
/// row and carries the merged extent once the sets settle.
struct row_state {
    int parent = 0;
    float top = 0.0F;
    float bottom = 0.0F;
    float centre = 0.0F;
};

/// The rows a layout settled on, plus the row each card ended up on, or `-1`
/// for a card no request draws.
struct row_layout {
    std::vector<row_state> rows;
    std::vector<int> card_rows;
};

/// A pair of rows, ordered from the upper row to the lower one.
using row_pair = std::pair<int, int>;

/// The per-row-pair counters and trunk levels the cross-row routes need.
struct pair_stats {
    std::map<row_pair, int> counts;
    std::map<row_pair, int> vertical;
    std::map<std::pair<std::size_t, int>, int> branches;
    std::map<row_pair, float> trunks;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_LINK_ROUTING_INTERNAL_TYPES_H
