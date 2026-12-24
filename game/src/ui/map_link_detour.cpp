#include "manotete/game/ui/map_link_detour.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <vector>

namespace manotete::game::ui {
namespace {
constexpr float link_gap = 14.0F;

/// A detour needs room to read as a separate path, not as a card border.
constexpr float detour_gap = 24.0F;

float bottom(const link_card &card) { return card.y + card.height; }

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

/// Frame-drawing and state-mutating helpers for the map link detour module.
struct map_link_detour_local {
    static void append_anchor(link_route &route, const link_anchor &point);

    static void append_detour(link_route &route,
                              const std::vector<link_anchor> &path);

    static bool apply_hop(link_route &route, std::vector<link_anchor> &original,
                          std::size_t i, const link_anchor &start,
                          const link_anchor &end, float shift,
                          std::span<const link_card> hit,
                          const std::vector<link_card> &obstacles);

    static bool corner_route(link_route &route,
                             const std::vector<link_anchor> &original,
                             std::size_t i, const link_anchor &start,
                             const link_anchor &end,
                             std::span<const link_card> hit,
                             const std::vector<link_card> &obstacles);
};

void map_link_detour_local::append_anchor(link_route &route,
                                          const link_anchor &point) {
    if (route.points.back().x == point.x && route.points.back().y == point.y) {
        return;
    }

    if (route.points.size() >= 2) {
        const link_anchor &previous = route.points.at(route.points.size() - 2);
        const link_anchor &last = route.points.back();

        const bool vertical =
            previous.x == last.x && last.x == point.x &&
            (point.y - last.y) * (last.y - previous.y) >= 0.0F;

        const bool horizontal =
            previous.y == last.y && last.y == point.y &&
            (point.x - last.x) * (last.x - previous.x) >= 0.0F;

        if (vertical || horizontal) {
            route.points.back() = point;
            return;
        }
    }

    route.points.push_back(point);
}

/// A card can cover the bend itself, so both legs must detour as one path.
/// @param start Starting position or index, inclusive.
/// @param corner Read-only link_anchor borrowed for the call.
/// @param finish Read-only link_anchor borrowed for the call.
/// @param hit Cards a segment crosses, used to compute detours.
/// @param obstacles Boxes a route must clear.
/// @return The requested value, or nullopt when none is available.
/// @throws std::bad_alloc when allocating state or buffers.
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
                float cost = 0.0F;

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

/// The cards a detour must respect: everything visible except the endpoints.
/// @param cards Laid-out link cards whose boxes are considered.
/// @param from Starting position or state of the transition.
/// @param to Ending position or state of the transition.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating state or buffers.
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

/// @param anchor Read-only link_anchor borrowed for the call.
/// @param horizontal True along the horizontal axis, false along the vertical.
/// @param amount Signed offset along the segment axis.
link_anchor slid(const link_anchor &anchor, bool horizontal, float amount) {
    link_anchor value = anchor;

    if (horizontal) {
        value.x += amount;
    } else {
        value.y += amount;
    }

    return value;
}

/// The side-clearing offsets around the cards a segment hits.
/// @param hit Cards a segment crosses, used to compute detours.
/// @param horizontal True along the horizontal axis, false along the vertical.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating state or buffers.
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

/// The nearest four-point detour across `offset` that clears every card.
/// @param start Starting position or index, inclusive.
/// @param finish Read-only link_anchor borrowed for the call.
/// @param horizontal True along the horizontal axis, false along the vertical.
/// @param offsets Read-only std::vector<float> borrowed for the call.
/// @param obstacles Boxes a route must clear.
/// @return The requested value, or nullopt when none is available.
/// @throws std::bad_alloc when allocating state or buffers.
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

/// The early sideways hop a vertical segment takes before the row it enters.
/// @param start Starting position or index, inclusive.
/// @param end Ending position or index, exclusive where half-open.
/// @param shift Scalar value in shift, in the units of the surrounding layout.
/// @param hit Cards a segment crosses, used to compute detours.
/// @param obstacles Boxes a route must clear.
/// @return The requested value, or nullopt when none is available.
/// @throws std::bad_alloc when allocating state or buffers.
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

/// Routes the corner shared with the next segment around its own hits too.
/// @param start Starting position or index, inclusive.
/// @param end Ending position or index, exclusive where half-open.
/// @param next Read-only link_anchor borrowed for the call.
/// @param hit Cards a segment crosses, used to compute detours.
/// @param obstacles Boxes a route must clear.
/// @return The requested value, or nullopt when none is available.
/// @throws std::bad_alloc when allocating state or buffers.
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

/// Appends a detour path; the shared first anchor is already on the route.
/// @param route Computed route carrying its anchors and cost.
/// @param path Game-form path using forward slashes.
/// @throws std::bad_alloc when allocating state or buffers.
void map_link_detour_local::append_detour(
    link_route &route, const std::vector<link_anchor> &path) {
    for (const link_anchor &point : path) {
        map_link_detour_local::append_anchor(route, point);
    }
}

/// Applies the early hop and moves the shared endpoint onto its side lane.
/// @param route Computed route carrying its anchors and cost.
/// @param original State before the operation, kept for rollback.
/// @param i Count or index used by i.
/// @param start Starting position or index, inclusive.
/// @param end Ending position or index, exclusive where half-open.
/// @param shift Scalar value in shift, in the units of the surrounding layout.
/// @param hit Cards a segment crosses, used to compute detours.
/// @param obstacles Boxes a route must clear.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool map_link_detour_local::apply_hop(link_route &route,
                                      std::vector<link_anchor> &original,
                                      std::size_t i, const link_anchor &start,
                                      const link_anchor &end, float shift,
                                      std::span<const link_card> hit,
                                      const std::vector<link_card> &obstacles) {
    const std::optional<std::vector<link_anchor>> hop =
        early_turn(start, end, shift, hit, obstacles);

    if (!hop) {
        return false;
    }

    map_link_detour_local::append_detour(route, *hop);
    original.at(i).x = hop->back().x;

    return true;
}

/// Whether the bend shared with the next segment could be routed around.
/// @param route Computed route carrying its anchors and cost.
/// @param original State before the operation, kept for rollback.
/// @param i Count or index used by i.
/// @param start Starting position or index, inclusive.
/// @param end Ending position or index, exclusive where half-open.
/// @param hit Cards a segment crosses, used to compute detours.
/// @param obstacles Boxes a route must clear.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool map_link_detour_local::corner_route(
    link_route &route, const std::vector<link_anchor> &original, std::size_t i,
    const link_anchor &start, const link_anchor &end,
    std::span<const link_card> hit, const std::vector<link_card> &obstacles) {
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

    map_link_detour_local::append_detour(route, *corner);

    return true;
}
} // namespace

/// Detours only around cards actually hit, without changing the route ports.
/// @param route Computed route carrying its anchors and cost.
/// @param cards Laid-out link cards whose boxes are considered.
/// @param from Starting position or state of the transition.
/// @param to Ending position or state of the transition.
/// @throws std::bad_alloc when allocating state or buffers.
void map_link_detour_helpers::avoid_link_cards(
    link_route &route, const std::vector<link_card> &cards, std::size_t from,
    std::size_t to) {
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
            map_link_detour_local::append_anchor(route, end);
            continue;
        }

        const bool horizontal = start.y == end.y;
        const float delta = horizontal ? end.x - start.x : end.y - start.y;
        const float direction = delta >= 0.0F ? 1.0F : -1.0F;
        const float lead = std::min(link_gap, std::abs(delta) * 0.25F);
        const float shift = direction * lead;

        const bool early = !horizontal && i + 1 < original.size() &&
                           original.at(i + 1).y == end.y;

        if (early &&
            map_link_detour_local::apply_hop(route, original, i, start, end,
                                             shift, hit, obstacles)) {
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
            map_link_detour_local::append_detour(route, *best);
            map_link_detour_local::append_anchor(route, end);
            continue;
        }

        if (map_link_detour_local::corner_route(route, original, i, start, end,
                                                hit, obstacles)) {
            ++i;
            continue;
        }

        map_link_detour_local::append_anchor(route, end);
    }
}
} // namespace manotete::game::ui
