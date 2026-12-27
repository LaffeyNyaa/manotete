#ifndef MANOTETE_GAME_UI_LINK_ROW_ROUTING_H
#define MANOTETE_GAME_UI_LINK_ROW_ROUTING_H

#include <cstddef>
#include <map>
#include <utility>
#include <vector>

#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui {
/// The row-aware link routing: cards sharing a visual row are merged into one
/// row, a request between two rows leaves through the trunk its neighbours
/// share, and a same-row request stays straight under the cards drawn over it.
struct link_row_routing {
    /// One visual row of cards, as the union-find node that merges cards
    /// sharing a row and carries the merged extent once the sets settle.
    struct row_state {
        int parent = 0;
        float top = 0.0F;
        float bottom = 0.0F;
        float centre = 0.0F;
    };

    /// The rows a layout settled on, plus the row each card ended up on, or
    /// `-1` for a card no request draws.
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

    /// The root of the set one card's row was merged into, path-compressed so
    /// the whole layout settles in nearly linear time.
    /// @param rows Union-find nodes of the rows being merged.
    /// @param index Count or index used by index.
    /// @return The root index of the merged set.
    static int find_row(std::vector<row_state> &rows, int index);

    /// Merges the cards that share a visual row, so a link between two cards of
    /// one row leaves straight instead of bending around them.
    /// @param cards Laid-out link cards whose boxes are considered.
    /// @param participating Read-only std::vector<bool> borrowed for the call.
    /// @return The settled rows and the row each card landed on.
    /// @throws std::bad_alloc when allocating state or buffers.
    static row_layout build_rows(const std::vector<link_card> &cards,
                                 const std::vector<bool> &participating);

    /// A straight run between two cards of the same row.
    /// @param from Read-only link_card borrowed for the call.
    /// @param to Read-only link_card borrowed for the call.
    /// @param faint True when the leg is drawn with reduced emphasis.
    /// @return The computed route.
    static link_route direct_route(const link_card &from, const link_card &to,
                                   bool faint);

    /// Counts the requests between each pair of rows and fixes where each
    /// pair's trunk runs, so the cross-row routes share one level.
    /// @param cards Laid-out link cards whose boxes are considered.
    /// @param requests The requested links to route.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param stats Borrowed pair_stats supplied by the caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void collect_pair_stats(const std::vector<link_card> &cards,
                                   const std::vector<link_request> &requests,
                                   const row_layout &layout, pair_stats &stats);

    /// Routes a request whose cards live on different rows.
    /// @param cards Laid-out link cards whose boxes are considered.
    /// @param request Read-only link_request borrowed for the call.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param stats Borrowed pair_stats supplied by the caller.
    /// @return The computed route.
    /// @throws std::bad_alloc when allocating state or buffers.
    static link_route cross_row_route(const std::vector<link_card> &cards,
                                      const link_request &request,
                                      const row_layout &layout,
                                      pair_stats &stats);

    /// Routes every requested link, bending the ones that would cross a card.
    /// @param cards Laid-out link cards whose boxes are considered.
    /// @param requests The requested links to route.
    /// @return One route per routable request, in request order.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::vector<link_route>
    route_all(const std::vector<link_card> &cards,
              const std::vector<link_request> &requests);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LINK_ROW_ROUTING_H
