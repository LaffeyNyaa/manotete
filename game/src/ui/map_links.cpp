#include "mano/game/ui/map_links.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace mano::game::ui {
namespace {

constexpr float link_gap = 14.0f;

/** A detour needs room to read as a separate path, not as a card border. */
constexpr float detour_gap = 24.0f;

bool same_floor(float a, float b) {
    return std::lround(a / data::floor_height) ==
           std::lround(b / data::floor_height);
}

bool lists_scene(const data::scene &scene, std::size_t index) {
    return std::find(scene.adjacent.begin(), scene.adjacent.end(),
                     static_cast<int>(index)) != scene.adjacent.end();
}

bool on_storey(const data::scene &scene, const link_card &card, float floor_y) {
    return card.ghost || same_floor(scene.position[1], floor_y);
}

int rounded(float value) { return static_cast<int>(std::lround(value)); }

float centre_y(const link_card &card) { return card.y + card.height * 0.5f; }

float centre_x(const link_card &card) { return card.x + card.width * 0.5f; }

float bottom(const link_card &card) { return card.y + card.height; }

/** Negative when the two cards overlap vertically, i.e. share a row. */
float vertical_gap(const link_card &a, const link_card &b) {
    return std::abs(centre_y(a) - centre_y(b)) - (a.height + b.height) * 0.5f;
}

/** A same-row link passes under the cards drawn over it, so it stays straight
    instead of bending around a card that will hide that part of the line. */
bool same_row_link(const link_card &from, const link_card &to) {
    return vertical_gap(from, to) < 0.0f;
}

link_anchor centre_anchor(const link_card &card, float y) {
    return {centre_x(card), y};
}

struct row_state {
    int parent = 0;
    float top = 0.0f;
    float bottom = 0.0f;
    float centre = 0.0f;
};

int find_row(std::vector<row_state> &rows, int index) {
    int root = index;

    while (rows[root].parent != root) {
        root = rows[root].parent;
    }

    while (rows[index].parent != root) {
        const int next = rows[index].parent;
        rows[index].parent = root;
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
        if (participating[i]) {
            indices.push_back(static_cast<int>(i));
        }
    }

    std::vector<row_state> rows(indices.size());
    row_layout layout;
    layout.card_rows.assign(cards.size(), -1);

    for (std::size_t i = 0; i < indices.size(); ++i) {
        const link_card &card = cards[indices[i]];
        rows[i].parent = static_cast<int>(i);
        rows[i].top = card.y;
        rows[i].bottom = bottom(card);
        rows[i].centre = centre_y(card);
        layout.card_rows[indices[i]] = static_cast<int>(i);
    }

    for (std::size_t i = 0; i < indices.size(); ++i) {
        for (std::size_t j = i + 1; j < indices.size(); ++j) {
            if (vertical_gap(cards[indices[i]], cards[indices[j]]) < 0.0f) {
                rows[find_row(rows, static_cast<int>(j))].parent =
                    find_row(rows, static_cast<int>(i));
            }
        }
    }

    std::vector<int> counts(rows.size(), 0);
    std::vector<float> tops(rows.size(), 0.0f);
    std::vector<float> bottoms(rows.size(), 0.0f);
    std::vector<float> centres(rows.size(), 0.0f);

    for (std::size_t i = 0; i < indices.size(); ++i) {
        const link_card &card = cards[indices[i]];
        const int root = find_row(rows, static_cast<int>(i));
        layout.card_rows[indices[i]] = root;

        if (counts[root] == 0) {
            tops[root] = card.y;
            bottoms[root] = bottom(card);
        } else {
            tops[root] = std::min(tops[root], card.y);
            bottoms[root] = std::max(bottoms[root], bottom(card));
        }

        centres[root] += centre_y(card);
        ++counts[root];
    }

    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (counts[i] > 0) {
            rows[i].top = tops[i];
            rows[i].bottom = bottoms[i];
            rows[i].centre = centres[i] / static_cast<float>(counts[i]);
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

        return {{{start, {start.x, trunk}, {end.x, trunk}, end}}, faint};
    }

    const bool rightwards = centre_x(to) >= centre_x(from);

    const link_anchor start{rightwards ? from.x + from.width : from.x,
                            centre_y(from)};

    const link_anchor end{rightwards ? to.x : to.x + to.width, centre_y(to)};

    if (start.y == end.y) {
        return {{{start, end}}, faint};
    }

    const float middle_x = (start.x + end.x) * 0.5f;

    return {{{start, {middle_x, start.y}, {middle_x, end.y}, end}}, faint};
}

link_route trunk_route(const link_card &upper, const link_card &lower,
                       float trunk, bool faint) {
    const link_anchor start = centre_anchor(upper, bottom(upper));
    const link_anchor end = centre_anchor(lower, lower.y);

    return {{{start, {start.x, trunk}, {end.x, trunk}, end}}, faint};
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

    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].parent != static_cast<int>(i)) {
            continue;
        }

        if (rows[i].centre > candidate_centre &&
            rows[i].centre < upper_centre) {
            return false;
        }
    }

    return true;
}

link_route side_branch_route(const link_card &upper, const link_card &lower,
                             bool faint) {
    const bool rightwards = centre_x(upper) > centre_x(lower);
    const link_anchor start = centre_anchor(upper, bottom(upper));

    const link_anchor end{rightwards ? lower.x + lower.width : lower.x,
                          centre_y(lower)};

    return {{{start, {start.x, end.y}, end}}, faint};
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
    for (std::size_t i = 1; i < points.size(); ++i) {
        for (const link_card &card : obstacles) {
            if (segment_hits_card(points[i - 1], points[i], card)) {
                return false;
            }
        }
    }

    return true;
}

void append_anchor(link_route &route, const link_anchor &point) {
    if (route.points.back().x == point.x && route.points.back().y == point.y) {
        return;
    }

    if (route.points.size() >= 2) {
        const link_anchor &previous = route.points[route.points.size() - 2];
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
              const link_anchor &finish, const std::vector<link_card> &hit,
              const std::vector<link_card> &obstacles) {
    std::vector<float> xs{corner.x};
    std::vector<float> ys{corner.y};

    for (const link_card &card : hit) {
        xs.push_back(card.x - link_gap);
        xs.push_back(card.x + card.width + link_gap);
        ys.push_back(card.y - link_gap);
        ys.push_back(bottom(card) + link_gap);
    }

    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());

    std::optional<std::vector<link_anchor>> best;
    float best_cost = std::numeric_limits<float>::infinity();

    for (const float x : xs) {
        for (const float y : ys) {
            const std::vector<std::vector<link_anchor>> candidates{
                {{start, {x, start.y}, {x, y}, {finish.x, y}, finish}},
                {{start, {start.x, y}, {x, y}, {x, finish.y}, finish}}};

            for (const std::vector<link_anchor> &candidate : candidates) {
                float cost = 0.0f;

                for (std::size_t i = 1; i < candidate.size(); ++i) {
                    cost += std::abs(candidate[i].x - candidate[i - 1].x) +
                            std::abs(candidate[i].y - candidate[i - 1].y);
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

/** Detours only around cards actually hit, without changing the route ports. */
void avoid_cards(link_route &route, const std::vector<link_card> &cards,
                 std::size_t from, std::size_t to) {
    std::vector<link_card> obstacles;

    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (i != from && i != to && (cards[i].visible || cards[i].ghost)) {
            obstacles.push_back(cards[i]);
        }
    }

    if (obstacles.empty()) {
        return;
    }

    std::vector<link_anchor> original = route.points;
    route.points.clear();
    route.points.push_back(original.front());

    for (std::size_t i = 1; i < original.size(); ++i) {
        link_anchor start = original[i - 1];
        const link_anchor end = original[i];
        std::vector<link_card> hit;

        for (const link_card &card : obstacles) {
            if (segment_hits_card(start, end, card)) {
                hit.push_back(card);
            }
        }

        if (hit.empty()) {
            append_anchor(route, end);
            continue;
        }

        const bool horizontal = start.y == end.y;

        const float direction = horizontal ? (end.x >= start.x ? 1.0f : -1.0f)
                                           : (end.y >= start.y ? 1.0f : -1.0f);

        const float lead = std::min(
            link_gap,
            std::abs(horizontal ? end.x - start.x : end.y - start.y) * 0.25f);

        if (!horizontal && i + 1 < original.size() &&
            original[i + 1].y == end.y) {
            std::vector<float> offsets;

            for (const link_card &card : hit) {
                offsets.push_back(card.x - link_gap);
                offsets.push_back(card.x + card.width + link_gap);
            }

            const link_anchor turn{start.x, start.y + direction * lead};
            std::optional<std::vector<link_anchor>> best;
            float best_cost = std::numeric_limits<float>::infinity();

            for (const float offset : offsets) {
                const std::vector<link_anchor> candidate{
                    start, turn, {offset, turn.y}, {offset, end.y}};

                const float cost = std::abs(offset - start.x);

                if (cost < best_cost &&
                    path_clears_cards(candidate, obstacles)) {
                    best = candidate;
                    best_cost = cost;
                }
            }

            if (best) {
                for (const link_anchor &point : *best) {
                    append_anchor(route, point);
                }

                original[i].x = best->back().x;
                continue;
            }
        }

        if (i == 1) {
            if (horizontal) {
                start.x += direction * lead;
            } else {
                start.y += direction * lead;
            }
        }

        link_anchor finish = end;

        if (i + 1 == original.size()) {
            if (horizontal) {
                finish.x -= direction * lead;
            } else {
                finish.y -= direction * lead;
            }
        }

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

        std::optional<std::vector<link_anchor>> best;
        float best_cost = std::numeric_limits<float>::infinity();

        for (const float offset : offsets) {
            const link_anchor first{horizontal ? start.x : offset,
                                    horizontal ? offset : start.y};

            const link_anchor second{horizontal ? finish.x : offset,
                                     horizontal ? offset : finish.y};

            const std::vector<link_anchor> candidate{start, first, second,
                                                     finish};

            const float cost =
                std::abs(offset - (horizontal ? start.y : start.x));

            if (cost < best_cost && path_clears_cards(candidate, obstacles)) {
                best = candidate;
                best_cost = cost;
            }
        }

        if (best) {
            for (const link_anchor &point : *best) {
                append_anchor(route, point);
            }

            append_anchor(route, end);
        } else if (i + 1 < original.size()) {
            const link_anchor &next = original[i + 1];
            const bool turns = (end.x == next.x) != (end.y == next.y);
            std::vector<link_card> corner_hits = hit;

            for (const link_card &card : obstacles) {
                if (segment_hits_card(end, next, card)) {
                    corner_hits.push_back(card);
                }
            }

            if (turns) {
                if (const auto corner = detour_corner(start, end, next,
                                                      corner_hits, obstacles)) {
                    for (const link_anchor &point : *corner) {
                        append_anchor(route, point);
                    }

                    ++i;
                    continue;
                }
            }

            append_anchor(route, end);
        } else {
            append_anchor(route, end);
        }
    }
}

/** A half-open integer interval on one axis. */
struct span {
    int begin = 0;
    int end = 0;
};

/** A two-dp axis-aligned leg as a half-open integer rectangle. */
struct leg_rect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    bool faint = false;
};

/** Turns an axis-aligned leg into its rectangle, or nothing if it is sloped. */
std::optional<leg_rect> leg_rectangle(int from_x, int from_y, int to_x,
                                      int to_y, bool faint) {
    if (from_y == to_y) {
        return leg_rect{std::min(from_x, to_x), from_y - 1,
                        std::max(from_x, to_x) + 1, from_y + 1, faint};
    }

    if (from_x == to_x) {
        return leg_rect{from_x - 1, std::min(from_y, to_y), from_x + 1,
                        std::max(from_y, to_y) + 1, faint};
    }

    return std::nullopt;
}

/** Merges overlapping or touching spans into a sorted disjoint union. */
std::vector<span> union_spans(std::vector<span> values) {
    std::sort(values.begin(), values.end(), [](const span &a, const span &b) {
        return a.begin < b.begin || (a.begin == b.begin && a.end < b.end);
    });

    std::vector<span> result;

    for (const span &value : values) {
        if (!result.empty() && value.begin <= result.back().end) {
            result.back().end = std::max(result.back().end, value.end);
        } else {
            result.push_back(value);
        }
    }

    return result;
}

/** Removes every covered part of cut from the sorted disjoint base spans. */
std::vector<span> subtract_spans(const std::vector<span> &base,
                                 const std::vector<span> &cut) {
    std::vector<span> result;

    for (const span &value : base) {
        int begin = value.begin;

        for (const span &removed : cut) {
            if (removed.end <= begin) {
                continue;
            }

            if (removed.begin >= value.end) {
                break;
            }

            if (removed.begin > begin) {
                result.push_back({begin, removed.begin});
            }

            begin = std::max(begin, removed.end);

            if (begin >= value.end) {
                break;
            }
        }

        if (begin < value.end) {
            result.push_back({begin, value.end});
        }
    }

    return result;
}

using run_key = std::tuple<int, int, bool>;
using row_span = std::pair<int, int>;

/** Merges identical runs across consecutive rows into final rectangles. */
std::vector<link_segment>
merge_runs(const std::map<run_key, std::vector<row_span>> &grouped) {
    std::vector<link_segment> segments;

    for (const auto &[key, spans] : grouped) {
        std::vector<row_span> merged;

        for (const row_span &value : spans) {
            if (!merged.empty() && value.first <= merged.back().second + 1) {
                merged.back().second =
                    std::max(merged.back().second, value.second);
            } else {
                merged.push_back(value);
            }
        }

        for (const auto &[first, last] : merged) {
            segments.push_back({std::get<0>(key), first, std::get<1>(key),
                                last - first + 1, std::get<2>(key)});
        }
    }

    return segments;
}

} // namespace

std::vector<link_request> link_requests(const data::map &map_data,
                                        float floor_y,
                                        const std::vector<link_card> &cards) {
    std::vector<link_request> requests;
    const std::size_t count = std::min(map_data.scenes.size(), cards.size());

    for (std::size_t from = 0; from < count; ++from) {
        if (!on_storey(map_data.scenes[from], cards[from], floor_y)) {
            continue;
        }

        for (std::size_t to = from + 1; to < count; ++to) {
            if (!on_storey(map_data.scenes[to], cards[to], floor_y)) {
                continue;
            }

            if (!lists_scene(map_data.scenes[from], to) &&
                !lists_scene(map_data.scenes[to], from)) {
                continue;
            }

            const bool faint =
                !same_floor(map_data.scenes[from].position[1], floor_y) ||
                !same_floor(map_data.scenes[to].position[1], floor_y) ||
                cards[from].ghost || cards[to].ghost;

            requests.push_back({from, to, faint});
        }
    }

    return requests;
}

link_route route_link(const link_card &from, const link_card &to, bool faint) {
    return direct_route(from, to, faint);
}

std::vector<link_route> route_links(const std::vector<link_card> &cards,
                                    const std::vector<link_request> &requests) {
    std::vector<bool> participating(cards.size(), false);

    for (const link_request &request : requests) {
        if (request.from >= cards.size() || request.to >= cards.size()) {
            continue;
        }

        const link_card &from = cards[request.from];
        const link_card &to = cards[request.to];

        if ((from.visible || from.ghost) && (to.visible || to.ghost)) {
            participating[request.from] = true;
            participating[request.to] = true;
        }
    }

    const row_layout layout = build_rows(cards, participating);
    const std::vector<row_state> &rows = layout.rows;
    std::map<row_pair, int> pair_counts;
    std::map<row_pair, int> vertical_counts;
    std::map<std::pair<std::size_t, int>, int> branch_counts;
    std::map<row_pair, float> trunks;

    for (const link_request &request : requests) {
        if (request.from >= cards.size() || request.to >= cards.size() ||
            layout.card_rows[request.from] < 0 ||
            layout.card_rows[request.to] < 0) {
            continue;
        }

        const int from_row = layout.card_rows[request.from];
        const int to_row = layout.card_rows[request.to];

        if (from_row == to_row) {
            continue;
        }

        const row_pair pair = oriented_pair(rows, from_row, to_row);

        const std::size_t upper_index =
            pair.first == from_row ? request.from : request.to;

        ++pair_counts[pair];
        ++branch_counts[{upper_index, pair.second}];

        const link_card &upper = cards[upper_index];

        const link_card &lower =
            cards[upper_index == request.from ? request.to : request.from];

        if (centre_x(upper) == centre_x(lower)) {
            ++vertical_counts[pair];
        }
    }

    for (const auto &[pair, count] : pair_counts) {
        trunks[pair] =
            (rows.at(pair.first).bottom + rows.at(pair.second).top) * 0.5f;
    }

    std::vector<link_route> routes;
    routes.reserve(requests.size());

    for (const link_request &request : requests) {
        if (request.from >= cards.size() || request.to >= cards.size() ||
            layout.card_rows[request.from] < 0 ||
            layout.card_rows[request.to] < 0) {
            continue;
        }

        const link_card &from = cards[request.from];
        const link_card &to = cards[request.to];
        const int from_row = layout.card_rows[request.from];
        const int to_row = layout.card_rows[request.to];
        link_route route;

        if (from_row == to_row) {
            route = direct_route(from, to, request.faint);
        } else {
            const row_pair pair = oriented_pair(rows, from_row, to_row);
            const bool from_upper = pair.first == from_row;

            const link_card &upper = from_upper ? from : to;
            const link_card &lower = from_upper ? to : from;

            const std::size_t upper_index =
                from_upper ? request.from : request.to;

            const bool dominant = std::abs(centre_x(upper) - centre_x(lower)) >
                                  std::abs(centre_y(upper) - centre_y(lower));

            const bool side_branch =
                dominant && pair_counts.at(pair) - vertical_counts[pair] == 1;

            if (side_branch) {
                route = side_branch_route(upper, lower, request.faint);
            } else {
                float trunk = trunks.at(pair);

                if (branch_counts.at({upper_index, pair.second}) > 1) {
                    for (const auto &[candidate, level] : trunks) {
                        if (candidate.second == pair.second &&
                            immediately_above(rows, candidate.first,
                                              pair.first)) {
                            trunk = std::min(trunk, level);
                        }
                    }
                }

                route = trunk_route(upper, lower, trunk, request.faint);
            }

            if (!from_upper) {
                std::reverse(route.points.begin(), route.points.end());
            }
        }

        if (from_row != to_row || !same_row_link(from, to)) {
            avoid_cards(route, cards, request.from, request.to);
        }

        routes.push_back(std::move(route));
    }

    return routes;
}

std::vector<link_segment>
build_segments(const std::vector<link_route> &routes) {
    std::vector<leg_rect> rects;
    std::vector<int> boundaries;

    for (const link_route &route : routes) {
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            const std::optional<leg_rect> rect = leg_rectangle(
                rounded(route.points[i - 1].x), rounded(route.points[i - 1].y),
                rounded(route.points[i].x), rounded(route.points[i].y),
                route.faint);

            if (!rect) {
                continue;
            }

            boundaries.push_back(rect->top);
            boundaries.push_back(rect->bottom);
            rects.push_back(*rect);
        }
    }

    if (rects.empty()) {
        return {};
    }

    std::sort(boundaries.begin(), boundaries.end());

    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()),
                     boundaries.end());

    std::map<run_key, std::vector<row_span>> grouped;

    for (std::size_t i = 0; i + 1 < boundaries.size(); ++i) {
        const int first = boundaries[i];
        const int last = boundaries[i + 1];
        std::vector<span> solid;
        std::vector<span> faint;

        for (const leg_rect &rect : rects) {
            if (rect.top > first || rect.bottom < last) {
                continue;
            }

            const span value{rect.left, rect.right};

            if (rect.faint) {
                faint.push_back(value);
            } else {
                solid.push_back(value);
            }
        }

        const std::vector<span> solid_runs = union_spans(std::move(solid));

        const std::vector<span> faint_runs =
            subtract_spans(union_spans(std::move(faint)), solid_runs);

        for (const span &value : solid_runs) {
            grouped[{value.begin, value.end - value.begin, false}].emplace_back(
                first, last - 1);
        }

        for (const span &value : faint_runs) {
            grouped[{value.begin, value.end - value.begin, true}].emplace_back(
                first, last - 1);
        }
    }

    return merge_runs(grouped);
}

} // namespace mano::game::ui
