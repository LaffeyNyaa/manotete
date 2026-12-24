#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <ranges>
#include <utility>
#include <vector>

#include "manotete/game/ui/map_link_detour.h"
#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui {
namespace {
float centre_y(const link_card &card) { return card.y + (card.height * 0.5F); }

float centre_x(const link_card &card) { return card.x + (card.width * 0.5F); }

float bottom(const link_card &card) { return card.y + card.height; }

/// Negative when the two cards overlap vertically, i.e. share a row.
/// @param a Read-only link_card borrowed for the call.
/// @param b Read-only link_card borrowed for the call.
/// @return Computed value in the units of the surrounding layout.
float vertical_gap(const link_card &a, const link_card &b) {
    return std::abs(centre_y(a) - centre_y(b)) - ((a.height + b.height) * 0.5F);
}

/// A same-row link passes under the cards drawn over it, so it stays straight
/// instead of bending around a card that will hide that part of the line.
/// @param from Starting position or state of the transition.
/// @param to Ending position or state of the transition.
/// @return True when same row link holds; false otherwise.
bool same_row_link(const link_card &from, const link_card &to) {
    return vertical_gap(from, to) < 0.0F;
}

link_anchor centre_anchor(const link_card &card, float y) {
    return {.x = centre_x(card), .y = y};
}

struct row_state {
    int parent = 0;
    float top = 0.0F;
    float bottom = 0.0F;
    float centre = 0.0F;
};

/// Frame-drawing and state-mutating helpers for the map link routing module.
struct row_layout;
struct pair_stats;

struct map_link_routing_local {
    static link_route cross_row_route(const std::vector<link_card> &cards,
                                      const link_request &request,
                                      const row_layout &layout,
                                      pair_stats &stats);

    static void collect_pair_stats(const std::vector<link_card> &cards,
                                   const std::vector<link_request> &requests,
                                   const row_layout &layout, pair_stats &stats);

    static int find_row(std::vector<row_state> &rows, int index);
};

int map_link_routing_local::find_row(std::vector<row_state> &rows, int index) {
    int root = index;

    while (rows.at(root).parent != root) {
        root = rows.at(root).parent;
    }

    while (rows.at(index).parent != root) {
        const int next = rows.at(index).parent;
        rows.at(index).parent = root;
        index = next;
    }

    return root;
}

struct row_layout {
    std::vector<row_state> rows;
    std::vector<int> card_rows;
};

/// Only requested, drawable cards may join or bridge a visual row.
/// @param cards Laid-out link cards whose boxes are considered.
/// @param participating Read-only std::vector<bool> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
row_layout build_rows(const std::vector<link_card> &cards,
                      const std::vector<bool> &participating) {
    std::vector<int> indices;

    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (participating.at(i)) {
            indices.push_back(static_cast<int>(i));
        }
    }

    std::vector<row_state> rows(indices.size());
    row_layout layout;
    layout.card_rows.assign(cards.size(), -1);

    for (std::size_t i = 0; i < indices.size(); ++i) {
        const link_card &card = cards.at(indices.at(i));
        rows.at(i).parent = static_cast<int>(i);
        rows.at(i).top = card.y;
        rows.at(i).bottom = bottom(card);
        rows.at(i).centre = centre_y(card);
        layout.card_rows.at(indices.at(i)) = static_cast<int>(i);
    }

    for (std::size_t i = 0; i < indices.size(); ++i) {
        for (std::size_t j = i + 1; j < indices.size(); ++j) {
            if (vertical_gap(cards.at(indices.at(i)), cards.at(indices.at(j))) <
                0.0F) {
                rows.at(map_link_routing_local::find_row(rows,
                                                         static_cast<int>(j)))
                    .parent =
                    map_link_routing_local::find_row(rows, static_cast<int>(i));
            }
        }
    }

    std::vector<int> counts(rows.size(), 0);
    std::vector<float> tops(rows.size(), 0.0F);
    std::vector<float> bottoms(rows.size(), 0.0F);
    std::vector<float> centres(rows.size(), 0.0F);

    for (std::size_t i = 0; i < indices.size(); ++i) {
        const link_card &card = cards.at(indices.at(i));

        const int root =
            map_link_routing_local::find_row(rows, static_cast<int>(i));

        layout.card_rows.at(indices.at(i)) = root;

        if (counts.at(root) == 0) {
            tops.at(root) = card.y;
            bottoms.at(root) = bottom(card);
        } else {
            tops.at(root) = std::min(tops.at(root), card.y);
            bottoms.at(root) = std::max(bottoms.at(root), bottom(card));
        }

        centres.at(root) += centre_y(card);
        ++counts.at(root);
    }

    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (counts.at(i) > 0) {
            rows.at(i).top = tops.at(i);
            rows.at(i).bottom = bottoms.at(i);

            rows.at(i).centre =
                centres.at(i) / static_cast<float>(counts.at(i));
        }
    }

    layout.rows = std::move(rows);
    return layout;
}

link_route direct_route(const link_card &from, const link_card &to,
                        bool faint) {
    if (vertical_gap(from, to) >= 0.0F) {
        const bool downwards = centre_y(to) >= centre_y(from);

        const link_anchor start =
            centre_anchor(from, downwards ? bottom(from) : from.y);

        const link_anchor end =
            centre_anchor(to, downwards ? to.y : bottom(to));

        const float trunk = (start.y + end.y) * 0.5F;

        return {
            .points =
                {
                    {
                        start,
                        {.x = start.x, .y = trunk},
                        {.x = end.x, .y = trunk},
                        end,
                    },
                },
            .faint = faint,
        };
    }

    const bool rightwards = centre_x(to) >= centre_x(from);

    const link_anchor start{
        .x = rightwards ? from.x + from.width : from.x,
        .y = centre_y(from),
    };

    const link_anchor end{
        .x = rightwards ? to.x : to.x + to.width,
        .y = centre_y(to),
    };

    if (start.y == end.y) {
        return {.points = {{start, end}}, .faint = faint};
    }

    const float middle_x = (start.x + end.x) * 0.5F;

    return {
        .points =
            {
                {
                    start,
                    {.x = middle_x, .y = start.y},
                    {.x = middle_x, .y = end.y},
                    end,
                },
            },
        .faint = faint,
    };
}

link_route trunk_route(const link_card &upper, const link_card &lower,
                       float trunk, bool faint) {
    const link_anchor start = centre_anchor(upper, bottom(upper));
    const link_anchor end = centre_anchor(lower, lower.y);

    return {
        .points =
            {
                {
                    start,
                    {.x = start.x, .y = trunk},
                    {.x = end.x, .y = trunk},
                    end,
                },
            },
        .faint = faint,
    };
}

using row_pair = std::pair<int, int>;

row_pair oriented_pair(const std::vector<row_state> &rows, int first,
                       int second) {
    return rows.at(first).centre <= rows.at(second).centre
               ? row_pair{first, second}

               : row_pair{second, first};
}

bool immediately_above(const std::vector<row_state> &rows, int candidate,
                       int upper) {
    const float candidate_centre = rows.at(candidate).centre;
    const float upper_centre = rows.at(upper).centre;

    return std::ranges::none_of(
        std::views::iota(std::size_t{0}, rows.size()),
        [&rows, candidate_centre, upper_centre](std::size_t index) {
            return std::cmp_equal(rows.at(index).parent, index) &&
                   rows.at(index).centre > candidate_centre &&
                   rows.at(index).centre < upper_centre;
        });
}

link_route side_branch_route(const link_card &upper, const link_card &lower,
                             bool faint) {
    const bool rightwards = centre_x(upper) > centre_x(lower);
    const link_anchor start = centre_anchor(upper, bottom(upper));

    const link_anchor end{
        .x = rightwards ? lower.x + lower.width : lower.x,
        .y = centre_y(lower),
    };

    return {
        .points = {{start, {.x = start.x, .y = end.y}, end}},
        .faint = faint,
    };
}
} // namespace

link_route route_link(const link_card &from, const link_card &to, bool faint) {
    return direct_route(from, to, faint);
}

namespace {
/// The per-row-pair counters and trunk levels the cross-row routes need.
struct pair_stats {
    std::map<row_pair, int> counts;
    std::map<row_pair, int> vertical;
    std::map<std::pair<std::size_t, int>, int> branches;
    std::map<row_pair, float> trunks;
};

void map_link_routing_local::collect_pair_stats(
    const std::vector<link_card> &cards,
    const std::vector<link_request> &requests, const row_layout &layout,
    pair_stats &stats) {
    const std::vector<row_state> &rows = layout.rows;

    for (const link_request &request : requests) {
        if (request.from >= cards.size() || request.to >= cards.size() ||
            layout.card_rows.at(request.from) < 0 ||
            layout.card_rows.at(request.to) < 0) {
            continue;
        }

        const int from_row = layout.card_rows.at(request.from);
        const int to_row = layout.card_rows.at(request.to);

        if (from_row == to_row) {
            continue;
        }

        const row_pair pair = oriented_pair(rows, from_row, to_row);

        const std::size_t upper_index =
            pair.first == from_row ? request.from : request.to;

        ++stats.counts[pair];
        ++stats.branches[{upper_index, pair.second}];

        const link_card &upper = cards.at(upper_index);

        const link_card &lower =
            cards.at(upper_index == request.from ? request.to : request.from);

        if (centre_x(upper) == centre_x(lower)) {
            ++stats.vertical[pair];
        }
    }

    for (const auto &[pair, count] : stats.counts) {
        stats.trunks[pair] =
            (rows.at(pair.first).bottom + rows.at(pair.second).top) * 0.5F;
    }
}

/// Routes a request whose cards live on different rows.
/// @param cards Laid-out link cards whose boxes are considered.
/// @param request Read-only link_request borrowed for the call.
/// @param layout Precomputed boxes and metrics for this frame.
/// @param stats Borrowed pair_stats supplied by the caller.
/// @throws std::bad_alloc when allocating state or buffers.
link_route map_link_routing_local::cross_row_route(
    const std::vector<link_card> &cards, const link_request &request,
    const row_layout &layout, pair_stats &stats) {
    const std::vector<row_state> &rows = layout.rows;
    const link_card &from = cards.at(request.from);
    const link_card &to = cards.at(request.to);
    const int from_row = layout.card_rows.at(request.from);
    const int to_row = layout.card_rows.at(request.to);

    const row_pair pair = oriented_pair(rows, from_row, to_row);
    const bool from_upper = pair.first == from_row;

    const link_card &upper = from_upper ? from : to;
    const link_card &lower = from_upper ? to : from;

    const std::size_t upper_index = from_upper ? request.from : request.to;

    const bool dominant = std::abs(centre_x(upper) - centre_x(lower)) >
                          std::abs(centre_y(upper) - centre_y(lower));

    const bool side_branch =
        dominant && stats.counts.at(pair) - stats.vertical[pair] == 1;

    if (side_branch) {
        return side_branch_route(upper, lower, request.faint);
    }

    float trunk = stats.trunks.at(pair);

    if (stats.branches.at({upper_index, pair.second}) > 1) {
        for (const auto &[candidate, level] : stats.trunks) {
            if (candidate.second == pair.second &&
                immediately_above(rows, candidate.first, pair.first)) {
                trunk = std::min(trunk, level);
            }
        }
    }

    link_route route = trunk_route(upper, lower, trunk, request.faint);

    if (!from_upper) {
        std::ranges::reverse(route.points);
    }

    return route;
}
} // namespace

std::vector<link_route> route_links(const std::vector<link_card> &cards,
                                    const std::vector<link_request> &requests) {
    std::vector<bool> participating(cards.size(), false);

    for (const link_request &request : requests) {
        if (request.from >= cards.size() || request.to >= cards.size()) {
            continue;
        }

        const link_card &from = cards.at(request.from);
        const link_card &to = cards.at(request.to);

        if ((from.visible || from.ghost) && (to.visible || to.ghost)) {
            participating.at(request.from) = true;
            participating.at(request.to) = true;
        }
    }

    const row_layout layout = build_rows(cards, participating);
    pair_stats stats;
    map_link_routing_local::collect_pair_stats(cards, requests, layout, stats);

    std::vector<link_route> routes;
    routes.reserve(requests.size());

    for (const link_request &request : requests) {
        if (request.from >= cards.size() || request.to >= cards.size() ||
            layout.card_rows.at(request.from) < 0 ||
            layout.card_rows.at(request.to) < 0) {
            continue;
        }

        const link_card &from = cards.at(request.from);
        const link_card &to = cards.at(request.to);
        const int from_row = layout.card_rows.at(request.from);
        const int to_row = layout.card_rows.at(request.to);

        link_route route = from_row == to_row
                               ? direct_route(from, to, request.faint)
                               : map_link_routing_local::cross_row_route(
                                     cards, request, layout, stats);

        if (from_row != to_row || !same_row_link(from, to)) {
            map_link_detour_helpers::avoid_link_cards(route, cards,
                                                      request.from, request.to);
        }

        routes.push_back(std::move(route));
    }

    return routes;
}
} // namespace manotete::game::ui
