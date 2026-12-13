#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui {
namespace {
constexpr float link_gap = 14.0f;

/** A detour needs room to read as a separate path, not as a card border. */
constexpr float detour_gap = 24.0f;

float centre_y(const link_card &card) { return card.y + (card.height * 0.5f); }

float centre_x(const link_card &card) { return card.x + (card.width * 0.5f); }

float bottom(const link_card &card) { return card.y + card.height; }

/** Negative when the two cards overlap vertically, i.e. share a row. */
float vertical_gap(const link_card &a, const link_card &b) {
    return std::abs(centre_y(a) - centre_y(b)) - ((a.height + b.height) * 0.5f);
}

/** A same-row link passes under the cards drawn over it, so it stays straight
    instead of bending around a card that will hide that part of the line. */
bool same_row_link(const link_card &from, const link_card &to) {
    return vertical_gap(from, to) < 0.0f;
}

link_anchor centre_anchor(const link_card &card, float y) {
    return {.x = centre_x(card), .y = y};
}

struct row_state {
    int parent = 0;
    float top = 0.0f;
    float bottom = 0.0f;
    float centre = 0.0f;
};

int find_row(std::vector<row_state> &rows, int index) {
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

/** Only requested, drawable cards may join or bridge a visual row. */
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
                0.0f) {
                rows.at(find_row(rows, static_cast<int>(j))).parent =
                    find_row(rows, static_cast<int>(i));
            }
        }
    }

    std::vector<int> counts(rows.size(), 0);
    std::vector<float> tops(rows.size(), 0.0f);
    std::vector<float> bottoms(rows.size(), 0.0f);
    std::vector<float> centres(rows.size(), 0.0f);

    for (std::size_t i = 0; i < indices.size(); ++i) {
        const link_card &card = cards.at(indices.at(i));
        const int root = find_row(rows, static_cast<int>(i));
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
    if (vertical_gap(from, to) >= 0.0f) {
        const bool downwards = centre_y(to) >= centre_y(from);

        const link_anchor start =
            centre_anchor(from, downwards ? bottom(from) : from.y);

        const link_anchor end =
            centre_anchor(to, downwards ? to.y : bottom(to));

        const float trunk = (start.y + end.y) * 0.5f;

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

    const float middle_x = (start.x + end.x) * 0.5f;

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

bool segment_hits_card(const link_anchor &from, const link_anchor &to,
                       const link_card &card) {
    if (from.y == to.y) {
        return from.y > card.y && from.y < bottom(card) &&
               std::max(from.x, to.x) > card.x &&
               std::min(from.x, to.x) < card.x + card.width;
    }

    if (from.x == to.x) {
        return from.x > card.x && from.x < card.x + card.width &&
               std::max(from.y, to.y) > card.y &&
               std::min(from.y, to.y) < bottom(card);
    }

    return false;
}

bool path_clears_cards(const std::vector<link_anchor> &points,
                       const std::vector<link_card> &obstacles) {
    return std::ranges::none_of(
        std::views::iota(std::size_t{1}, points.size()),
        [&points, &obstacles](std::size_t index) {
            return std::ranges::any_of(
                obstacles, [&points, index](const link_card &card) {
                    return segment_hits_card(points.at(index - 1),
                                             points.at(index), card);
                });
        });
}

void append_anchor(link_route &route, const link_anchor &point) {
    if (route.points.back().x == point.x && route.points.back().y == point.y) {
        return;
    }

    if (route.points.size() >= 2) {
        const link_anchor &previous = route.points.at(route.points.size() - 2);
        const link_anchor &last = route.points.back();

        const bool vertical =
            previous.x == last.x && last.x == point.x &&
            (point.y - last.y) * (last.y - previous.y) >= 0.0f;

        const bool horizontal =
            previous.y == last.y && last.y == point.y &&
            (point.x - last.x) * (last.x - previous.x) >= 0.0f;

        if (vertical || horizontal) {
            route.points.back() = point;
            return;
        }
    }

    route.points.push_back(point);
}

/** A card can cover the bend itself, so both legs must detour as one path. */
std::optional<std::vector<link_anchor>>
detour_corner(const link_anchor &start, const link_anchor &corner,
              const link_anchor &finish, std::span<const link_card> hit,
              const std::vector<link_card> &obstacles) {
    std::vector<float> xs{corner.x};
    std::vector<float> ys{corner.y};

    for (const link_card &card : hit) {
        xs.push_back(card.x - link_gap);
        xs.push_back(card.x + card.width + link_gap);
        ys.push_back(card.y - link_gap);
        ys.push_back(bottom(card) + link_gap);
    }

    std::ranges::sort(xs);
    xs.erase(std::ranges::unique(xs).begin(), xs.end());
    std::ranges::sort(ys);
    ys.erase(std::ranges::unique(ys).begin(), ys.end());

    std::optional<std::vector<link_anchor>> best;
    float best_cost = std::numeric_limits<float>::infinity();

    for (const float x : xs) {
        for (const float y : ys) {
            const std::vector<std::vector<link_anchor>> candidates{
                {
                    {
                        start,
                        {.x = x, .y = start.y},
                        {.x = x, .y = y},
                        {.x = finish.x, .y = y},
                        finish,
                    },
                },

                {
                    {
                        start,
                        {.x = start.x, .y = y},
                        {.x = x, .y = y},
                        {.x = x, .y = finish.y},
                        finish,
                    },
                },
            };

            for (const std::vector<link_anchor> &candidate : candidates) {
                float cost = 0.0f;

                for (std::size_t i = 1; i < candidate.size(); ++i) {
                    cost +=
                        std::abs(candidate.at(i).x - candidate.at(i - 1).x) +
                        std::abs(candidate.at(i).y - candidate.at(i - 1).y);
                }

                if (cost < best_cost &&
                    path_clears_cards(candidate, obstacles)) {
                    best = candidate;
                    best_cost = cost;
                }
            }
        }
    }

    return best;
}

/** The cards a detour must respect: everything visible except the endpoints. */
std::vector<link_card> route_obstacles(const std::vector<link_card> &cards,
                                       std::size_t from, std::size_t to) {
    std::vector<link_card> obstacles;
    obstacles.reserve(cards.size());

    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (i != from && i != to &&
            (cards.at(i).visible || cards.at(i).ghost)) {
            obstacles.push_back(cards.at(i));
        }
    }

    return obstacles;
}

/** Moves an anchor along the segment axis by a signed amount. */
link_anchor slid(const link_anchor &anchor, bool horizontal, float amount) {
    link_anchor value = anchor;

    if (horizontal) {
        value.x += amount;
    } else {
        value.y += amount;
    }

    return value;
}

/** The side-clearing offsets around the cards a segment hits. */
std::vector<float> detour_offsets(const std::vector<link_card> &hit,
                                  bool horizontal) {
    std::vector<float> offsets;

    for (const link_card &card : hit) {
        if (horizontal) {
            offsets.push_back(card.y - detour_gap);
            offsets.push_back(bottom(card) + detour_gap);
        } else {
            offsets.push_back(card.x - link_gap);
            offsets.push_back(card.x + card.width + link_gap);
        }
    }

    return offsets;
}

/** The nearest four-point detour across `offset` that clears every card. */
std::optional<std::vector<link_anchor>>
best_detour(const link_anchor &start, const link_anchor &finish,
            bool horizontal, const std::vector<float> &offsets,
            const std::vector<link_card> &obstacles) {
    std::optional<std::vector<link_anchor>> best;
    float best_cost = std::numeric_limits<float>::infinity();

    for (const float offset : offsets) {
        const link_anchor first{
            .x = horizontal ? start.x : offset,
            .y = horizontal ? offset : start.y,
        };

        const link_anchor second{
            .x = horizontal ? finish.x : offset,
            .y = horizontal ? offset : finish.y,
        };

        const std::vector<link_anchor> candidate{start, first, second, finish};

        const float cost = std::abs(offset - (horizontal ? start.y : start.x));

        if (cost < best_cost && path_clears_cards(candidate, obstacles)) {
            best = candidate;
            best_cost = cost;
        }
    }

    return best;
}

/** The early sideways hop a vertical segment takes before the row it enters. */
std::optional<std::vector<link_anchor>>
early_turn(const link_anchor &start, const link_anchor &end, float shift,
           std::span<const link_card> hit,
           const std::vector<link_card> &obstacles) {
    std::vector<float> offsets;

    for (const link_card &card : hit) {
        offsets.push_back(card.x - link_gap);
        offsets.push_back(card.x + card.width + link_gap);
    }

    const link_anchor turn{
        .x = start.x,
        .y = start.y + shift,
    };

    std::optional<std::vector<link_anchor>> best;
    float best_cost = std::numeric_limits<float>::infinity();

    for (const float offset : offsets) {
        const std::vector<link_anchor> candidate{
            start,
            turn,
            {.x = offset, .y = turn.y},
            {.x = offset, .y = end.y},
        };

        const float cost = std::abs(offset - start.x);

        if (cost < best_cost && path_clears_cards(candidate, obstacles)) {
            best = candidate;
            best_cost = cost;
        }
    }

    return best;
}

/** Routes the corner shared with the next segment around its own hits too. */
std::optional<std::vector<link_anchor>>
corner_detour(const link_anchor &start, const link_anchor &end,
              const link_anchor &next, std::span<const link_card> hit,
              const std::vector<link_card> &obstacles) {
    std::vector<link_card> corner_hits{hit.begin(), hit.end()};

    for (const link_card &card : obstacles) {
        if (segment_hits_card(end, next, card)) {
            corner_hits.push_back(card);
        }
    }

    return detour_corner(start, end, next, corner_hits, obstacles);
}

/** Appends a detour path; the shared first anchor is already on the route. */
void append_detour(link_route &route, const std::vector<link_anchor> &path) {
    for (const link_anchor &point : path) {
        append_anchor(route, point);
    }
}

/** Applies the early hop and moves the shared endpoint onto its side lane. */
bool apply_hop(link_route &route, std::vector<link_anchor> &original,
               std::size_t i, const link_anchor &start, const link_anchor &end,
               float shift, std::span<const link_card> hit,
               const std::vector<link_card> &obstacles) {
    const std::optional<std::vector<link_anchor>> hop =
        early_turn(start, end, shift, hit, obstacles);

    if (!hop) {
        return false;
    }

    append_detour(route, *hop);
    original.at(i).x = hop->back().x;

    return true;
}

/** Whether the bend shared with the next segment could be routed around. */
bool corner_route(link_route &route, const std::vector<link_anchor> &original,
                  std::size_t i, const link_anchor &start,
                  const link_anchor &end, std::span<const link_card> hit,
                  const std::vector<link_card> &obstacles) {
    if (i + 1 >= original.size()) {
        return false;
    }

    const link_anchor &next = original.at(i + 1);

    if ((end.x == next.x) == (end.y == next.y)) {
        return false;
    }

    const std::optional<std::vector<link_anchor>> corner =
        corner_detour(start, end, next, hit, obstacles);

    if (!corner) {
        return false;
    }

    append_detour(route, *corner);

    return true;
}

/** Detours only around cards actually hit, without changing the route ports. */
void avoid_cards(link_route &route, const std::vector<link_card> &cards,
                 std::size_t from, std::size_t to) {
    const std::vector<link_card> obstacles = route_obstacles(cards, from, to);

    if (obstacles.empty()) {
        return;
    }

    std::vector<link_anchor> original = route.points;
    route.points.clear();
    route.points.push_back(original.front());

    for (std::size_t i = 1; i < original.size(); ++i) {
        link_anchor start = original.at(i - 1);
        const link_anchor end = original.at(i);
        std::vector<link_card> hit;

        std::ranges::copy_if(obstacles, std::back_inserter(hit),
                             [&start, &end](const link_card &card) {
                                 return segment_hits_card(start, end, card);
                             });

        if (hit.empty()) {
            append_anchor(route, end);
            continue;
        }

        const bool horizontal = start.y == end.y;
        const float delta = horizontal ? end.x - start.x : end.y - start.y;
        const float direction = delta >= 0.0f ? 1.0f : -1.0f;
        const float lead = std::min(link_gap, std::abs(delta) * 0.25f);
        const float shift = direction * lead;

        const bool early = !horizontal && i + 1 < original.size() &&
                           original.at(i + 1).y == end.y;

        if (early &&
            apply_hop(route, original, i, start, end, shift, hit, obstacles)) {
            continue;
        }

        if (i == 1) {
            start = slid(start, horizontal, shift);
        }

        const bool last = i + 1 == original.size();
        const link_anchor finish = last ? slid(end, horizontal, -shift) : end;

        const std::optional<std::vector<link_anchor>> best =
            best_detour(start, finish, horizontal,
                        detour_offsets(hit, horizontal), obstacles);

        if (best) {
            append_detour(route, *best);
            append_anchor(route, end);
            continue;
        }

        if (corner_route(route, original, i, start, end, hit, obstacles)) {
            ++i;
            continue;
        }

        append_anchor(route, end);
    }
}
} // namespace

link_route route_link(const link_card &from, const link_card &to, bool faint) {
    return direct_route(from, to, faint);
}

namespace {
/** The per-row-pair counters and trunk levels the cross-row routes need. */
struct pair_stats {
    std::map<row_pair, int> counts;
    std::map<row_pair, int> vertical;
    std::map<std::pair<std::size_t, int>, int> branches;
    std::map<row_pair, float> trunks;
};

void collect_pair_stats(const std::vector<link_card> &cards,
                        const std::vector<link_request> &requests,
                        const row_layout &layout, pair_stats &stats) {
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
            (rows.at(pair.first).bottom + rows.at(pair.second).top) * 0.5f;
    }
}

/** Routes a request whose cards live on different rows. */
link_route cross_row_route(const std::vector<link_card> &cards,
                           const link_request &request,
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
    collect_pair_stats(cards, requests, layout, stats);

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
                               : cross_row_route(cards, request, layout, stats);

        if (from_row != to_row || !same_row_link(from, to)) {
            avoid_cards(route, cards, request.from, request.to);
        }

        routes.push_back(std::move(route));
    }

    return routes;
}
} // namespace manotete::game::ui
