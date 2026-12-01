#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/data/model.h"
#include "mano/game/ui/map_links.h"

namespace {

using mano::game::data::floor_height;
using mano::game::data::map;
using mano::game::ui::build_segments;
using mano::game::ui::link_anchor;
using mano::game::ui::link_card;
using mano::game::ui::link_request;
using mano::game::ui::link_requests;
using mano::game::ui::link_route;
using mano::game::ui::link_segment;
using mano::game::ui::route_link;
using mano::game::ui::route_links;

bool overlaps(const link_segment &a, const link_segment &b) {
    return a.left < b.left + b.width && b.left < a.left + a.width &&
           a.top < b.top + b.height && b.top < a.top + a.height;
}

using pixel = std::tuple<int, int, bool>;

void add_pixel(std::set<pixel> &pixels, int x, int y, bool faint) {
    const auto opposite = pixels.find({x, y, !faint});

    if (opposite != pixels.end()) {
        if (!faint) {
            pixels.erase(opposite);
            pixels.emplace(x, y, false);
        }

        return;
    }

    pixels.emplace(x, y, faint);
}

void add_leg(std::set<pixel> &pixels, int from_x, int from_y, int to_x,
             int to_y, bool faint) {
    if (from_y == to_y) {
        const int top = from_y - 1;

        for (int x = std::min(from_x, to_x); x <= std::max(from_x, to_x); ++x) {
            add_pixel(pixels, x, top, faint);
            add_pixel(pixels, x, top + 1, faint);
        }
    } else if (from_x == to_x) {
        const int left = from_x - 1;

        for (int y = std::min(from_y, to_y); y <= std::max(from_y, to_y); ++y) {
            add_pixel(pixels, left, y, faint);
            add_pixel(pixels, left + 1, y, faint);
        }
    }
}

struct run {
    int left = 0;
    int top = 0;
    int width = 0;
    bool faint = false;
};

std::vector<link_segment> merge_pixels(const std::set<pixel> &pixels) {
    std::vector<pixel> ordered(pixels.begin(), pixels.end());

    std::sort(
        ordered.begin(), ordered.end(), [](const pixel &a, const pixel &b) {
            return std::tie(std::get<1>(a), std::get<2>(a), std::get<0>(a)) <
                   std::tie(std::get<1>(b), std::get<2>(b), std::get<0>(b));
        });

    std::vector<run> runs;
    int left = 0;
    int top = 0;
    int right = 0;
    bool faint = false;
    bool active = false;

    const auto flush = [&]() {
        if (active) {
            runs.push_back({left, top, right - left + 1, faint});
            active = false;
        }
    };

    for (const pixel &value : ordered) {
        const int x = std::get<0>(value);
        const int y = std::get<1>(value);
        const bool f = std::get<2>(value);

        if (!active || y != top || f != faint || x != right + 1) {
            flush();
            active = true;
            left = right = x;
            top = y;
            faint = f;
        } else {
            right = x;
        }
    }

    flush();

    std::map<std::tuple<int, int, bool>, std::vector<std::pair<int, int>>>
        grouped;

    for (const run &value : runs) {
        grouped[{value.left, value.width, value.faint}].emplace_back(value.top,
                                                                     value.top);
    }

    std::vector<link_segment> segments;

    for (const auto &[key, spans] : grouped) {
        std::vector<std::pair<int, int>> merged;

        for (const auto &span : spans) {
            if (!merged.empty() && span.first <= merged.back().second + 1) {
                merged.back().second =
                    std::max(merged.back().second, span.second);
            } else {
                merged.push_back(span);
            }
        }

        for (const auto &[first, last] : merged) {
            segments.push_back({std::get<0>(key), first, std::get<1>(key),
                                last - first + 1, std::get<2>(key)});
        }
    }

    return segments;
}

std::vector<link_segment>
reference_segments(const std::vector<link_route> &routes) {
    std::set<pixel> pixels;

    for (const link_route &route : routes) {
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            add_leg(
                pixels, static_cast<int>(std::lround(route.points[i - 1].x)),
                static_cast<int>(std::lround(route.points[i - 1].y)),
                static_cast<int>(std::lround(route.points[i].x)),
                static_cast<int>(std::lround(route.points[i].y)), route.faint);
        }
    }

    return merge_pixels(pixels);
}

using segment_key = std::tuple<int, int, int, int, bool>;

std::vector<segment_key> canonical(const std::vector<link_segment> &segments) {
    std::vector<segment_key> keys;
    keys.reserve(segments.size());

    for (const link_segment &segment : segments) {
        keys.emplace_back(segment.left, segment.top, segment.width,
                          segment.height, segment.faint);
    }

    std::sort(keys.begin(), keys.end());
    return keys;
}

void check_equivalent(const std::vector<link_route> &routes) {
    REQUIRE(canonical(build_segments(routes)) ==
            canonical(reference_segments(routes)));
}

struct branch_fixture {
    std::vector<link_card> cards;
    std::vector<link_request> requests;
};

branch_fixture make_branch_fixture() {
    branch_fixture fixture;

    for (int i = 0; i < 7; ++i) {
        fixture.cards.push_back(
            {100.0f + 190.0f * i, 100.0f, 150.0f, 80.0f, true, false});

        fixture.requests.push_back({static_cast<std::size_t>(i), 7, false});
    }

    fixture.cards.push_back({520.0f, 360.0f, 180.0f, 100.0f, true, false});
    fixture.cards.push_back({300.0f, 600.0f, 180.0f, 100.0f, true, false});
    fixture.cards.push_back({40.0f, 660.0f, 180.0f, 100.0f, true, false});
    fixture.cards.push_back({800.0f, 420.0f, 180.0f, 80.0f, true, false});
    fixture.cards.push_back({1050.0f, 510.0f, 180.0f, 80.0f, true, false});
    fixture.requests.push_back({7, 8, false});
    fixture.requests.push_back({7, 9, false});
    fixture.requests.push_back({7, 10, false});
    fixture.requests.push_back({11, 9, false});
    return fixture;
}

void check_orthogonal(const std::vector<link_route> &routes) {
    for (const link_route &route : routes) {
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            const link_anchor &from = route.points[i - 1];
            const link_anchor &to = route.points[i];

            INFO("leg " << i << ": " << from.x << ',' << from.y << " -> "
                        << to.x << ',' << to.y);

            REQUIRE((from.x == to.x) != (from.y == to.y));
        }
    }
}

void check_points(const link_route &route,
                  const std::vector<link_anchor> &expected) {
    REQUIRE(route.points.size() == expected.size());

    for (std::size_t i = 0; i < route.points.size(); ++i) {
        REQUIRE(route.points[i].x == expected[i].x);
        REQUIRE(route.points[i].y == expected[i].y);
    }
}

bool edge_midpoint(const link_card &card, const link_anchor &point) {
    const float x = card.x + card.width * 0.5f;
    const float y = card.y + card.height * 0.5f;

    return (point.x == x &&
            (point.y == card.y || point.y == card.y + card.height)) ||
           (point.y == y &&
            (point.x == card.x || point.x == card.x + card.width));
}

bool segment_enters_card(const link_anchor &from, const link_anchor &to,
                         const link_card &card) {
    if (from.y == to.y) {
        return from.y > card.y && from.y < card.y + card.height &&
               std::max(from.x, to.x) > card.x &&
               std::min(from.x, to.x) < card.x + card.width;
    }

    return from.x == to.x && from.x > card.x && from.x < card.x + card.width &&
           std::max(from.y, to.y) > card.y &&
           std::min(from.y, to.y) < card.y + card.height;
}

void check_avoids_other_cards(const branch_fixture &fixture,
                              const std::vector<link_route> &routes,
                              int crossing = -1) {
    for (std::size_t i = 0; i < routes.size(); ++i) {
        const link_request &request = fixture.requests[i];
        const link_route &route = routes[i];

        REQUIRE(
            edge_midpoint(fixture.cards[request.from], route.points.front()));

        REQUIRE(edge_midpoint(fixture.cards[request.to], route.points.back()));

        if (static_cast<int>(i) == crossing) {
            continue;
        }

        for (std::size_t j = 1; j < route.points.size(); ++j) {
            for (std::size_t k = 0; k < fixture.cards.size(); ++k) {
                if (k != request.from && k != request.to) {
                    REQUIRE_FALSE(segment_enters_card(route.points[j - 1],
                                                      route.points[j],
                                                      fixture.cards[k]));
                }
            }
        }
    }
}

} // namespace

TEST_CASE("same-row cards leave from their facing side edges", "[map]") {
    const link_card left{100.0f, 100.0f, 160.0f, 96.0f, true, false};
    const link_card right{600.0f, 100.0f, 160.0f, 96.0f, true, false};

    const link_route route = route_link(left, right, false);
    REQUIRE(route.points.size() == 2);
    REQUIRE_FALSE(route.faint);
    REQUIRE(route.points[0].x == 260.0f);
    REQUIRE(route.points[0].y == 148.0f);
    REQUIRE(route.points[1].x == 600.0f);
    REQUIRE(route.points[1].y == 148.0f);

    const link_route reverse = route_link(right, left, false);
    REQUIRE(reverse.points.size() == 2);
    REQUIRE(reverse.points[0].x == 600.0f);
    REQUIRE(reverse.points[0].y == 148.0f);
    REQUIRE(reverse.points[1].x == 260.0f);
    REQUIRE(reverse.points[1].y == 148.0f);

    REQUIRE(route_link(left, right, true).faint);
}

TEST_CASE("cards below or above leave from their horizontal edges", "[map]") {
    const link_card upper{100.0f, 100.0f, 160.0f, 96.0f, true, false};
    const link_card lower{600.0f, 400.0f, 160.0f, 96.0f, true, false};

    const link_route down = route_link(upper, lower, false);
    REQUIRE(down.points.size() == 4);
    REQUIRE(down.points[0].x == 180.0f);
    REQUIRE(down.points[0].y == 196.0f);
    REQUIRE(down.points[1].y == 298.0f);
    REQUIRE(down.points[2].y == 298.0f);
    REQUIRE(down.points[3].x == 680.0f);
    REQUIRE(down.points[3].y == 400.0f);

    const link_route up = route_link(lower, upper, false);
    REQUIRE(up.points.size() == 4);
    REQUIRE(up.points[0].x == 680.0f);
    REQUIRE(up.points[0].y == 400.0f);
    REQUIRE(up.points[1].y == 298.0f);
    REQUIRE(up.points[2].y == 298.0f);
    REQUIRE(up.points[3].x == 180.0f);
    REQUIRE(up.points[3].y == 196.0f);
}

TEST_CASE("route_links share one trunk across a visual row", "[map]") {
    const link_card upper0{100.0f, 100.0f, 120.0f, 80.0f, true, false};
    const link_card upper1{300.0f, 100.0f, 120.0f, 80.0f, true, false};
    const link_card upper2{500.0f, 100.0f, 120.0f, 80.0f, true, false};
    const link_card lower0{140.0f, 400.0f, 120.0f, 80.0f, true, false};
    const link_card lower1{340.0f, 400.0f, 120.0f, 80.0f, true, false};

    const std::vector<link_card> cards{upper0, upper1, upper2, lower0, lower1};

    const std::vector<link_request> requests{
        {0, 1, false}, {1, 2, false}, {0, 3, false}, {3, 4, false}};

    const std::vector<link_route> routes = route_links(cards, requests);
    REQUIRE(routes.size() == 4);

    const float upper_bottom = 180.0f;
    const float lower_top = 400.0f;
    const float trunk = (upper_bottom + lower_top) * 0.5f;

    for (std::size_t index = 0; index < 2; ++index) {
        const link_route &route = routes[index];

        REQUIRE(route.points.size() == 2);
        REQUIRE(route.points[0].y == 140.0f);
        REQUIRE(route.points[1].y == 140.0f);
        REQUIRE(route.points[0].x != route.points[1].x);
    }

    REQUIRE(routes[2].points.size() == 4);
    REQUIRE(routes[2].points[0].y == upper_bottom);
    REQUIRE(routes[2].points[1].y == trunk);
    REQUIRE(routes[2].points[2].y == trunk);
    REQUIRE(routes[2].points[3].y == lower_top);

    REQUIRE(routes[3].points.size() == 2);
    REQUIRE(routes[3].points[0].y == 440.0f);
    REQUIRE(routes[3].points[1].y == 440.0f);
    REQUIRE(routes[3].points[0].x != routes[3].points[1].x);
}

TEST_CASE("collinear horizontal legs merge into one spanning rectangle",
          "[map]") {
    const std::vector<link_route> routes{
        {{{100.0f, 100.0f}, {200.0f, 100.0f}}, false},
        {{{200.0f, 100.0f}, {300.0f, 100.0f}}, false}};

    const std::vector<link_segment> segments = build_segments(routes);
    REQUIRE(segments.size() == 1);
    REQUIRE(segments[0].left == 100);
    REQUIRE(segments[0].top == 99);
    REQUIRE(segments[0].width == 201);
    REQUIRE(segments[0].height == 2);
}

TEST_CASE("bent routes rasterise to non-overlapping two-dp strokes", "[map]") {
    const link_card upper{100.0f, 100.0f, 160.0f, 96.0f, true, false};
    const link_card lower{600.0f, 400.0f, 160.0f, 96.0f, true, false};

    const std::vector<link_segment> segments =
        build_segments({route_link(upper, lower, false)});

    REQUIRE(segments.size() == 3);

    for (std::size_t i = 0; i < segments.size(); ++i) {
        for (std::size_t j = i + 1; j < segments.size(); ++j) {
            REQUIRE_FALSE(overlaps(segments[i], segments[j]));
        }
    }

    for (const link_segment &segment : segments) {
        REQUIRE(std::min(segment.width, segment.height) == 2);
        REQUIRE_FALSE((segment.width == 2 && segment.height == 2));
    }
}

TEST_CASE("off-storey cards drop the request regardless of viewport", "[map]") {
    map map_data;
    map_data.scene_add("a", 0.0f, floor_height, 0.0f, 0.0f);
    map_data.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
    map_data.scenes[0].add_adjacent(1);

    const std::vector<link_card> cards{
        {100.0f, 100.0f, 160.0f, 96.0f, true, true},
        {400.0f, 100.0f, 160.0f, 96.0f, true, false}};

    const std::vector<link_request> requests =
        link_requests(map_data, 0.0f, cards);

    REQUIRE(requests.size() == 1);
    REQUIRE(requests[0].from == 0);
    REQUIRE(requests[0].to == 1);
    REQUIRE(requests[0].faint);

    SECTION("the reverse direction is deduplicated") {
        map_data.scenes[0].adjacent.clear();
        map_data.scenes[1].add_adjacent(0);

        const std::vector<link_request> reverse =
            link_requests(map_data, 0.0f, cards);

        REQUIRE(reverse.size() == 1);
    }

    SECTION("an off-screen ghost card still keeps the request") {
        std::vector<link_card> hidden = cards;
        hidden[0].visible = false;

        REQUIRE(link_requests(map_data, 0.0f, hidden).size() == 1);
    }

    SECTION("an off-storey non-ghost card drops the request") {
        std::vector<link_card> absent = cards;
        absent[0].ghost = false;

        REQUIRE(link_requests(map_data, 0.0f, absent).empty());
    }
}

TEST_CASE("rectangle sweep matches pixels for overlaid solid and faint legs",
          "[map]") {
    const std::vector<link_route> routes{
        {{{0.0f, 100.0f}, {200.0f, 100.0f}}, true},
        {{{120.0f, 100.0f}, {340.0f, 100.0f}}, false},
        {{{80.0f, 40.0f}, {80.0f, 160.0f}}, false},
        {{{260.0f, 60.0f}, {260.0f, 180.0f}}, true}};

    check_equivalent(routes);
}

TEST_CASE("rectangle sweep matches pixels for crossings and adjacent runs",
          "[map]") {
    const std::vector<link_route> routes{
        {{{10.0f, 0.0f}, {20.0f, 0.0f}}, false},
        {{{20.0f, 0.0f}, {30.0f, 0.0f}}, false},
        {{{32.0f, 0.0f}, {40.0f, 0.0f}}, false},
        {{{10.0f, 1.0f}, {30.0f, 1.0f}}, false},
        {{{25.0f, -10.0f}, {25.0f, 10.0f}}, true},
        {{{25.0f, -10.0f}, {25.0f, 10.0f}}, false},
        {{{60.0f, -5.0f}, {60.0f, 5.0f}}, true}};

    check_equivalent(routes);
}

TEST_CASE("rectangle sweep cost is independent of leg length", "[map]") {
    const std::vector<link_route> routes{
        {{{0.0f, 50000.0f}, {1000000.0f, 50000.0f}}, false}};

    const std::vector<link_segment> segments = build_segments(routes);
    REQUIRE(segments.size() == 1);
    REQUIRE(segments[0].left == 0);
    REQUIRE(segments[0].top == 49999);
    REQUIRE(segments[0].width == 1000001);
    REQUIRE(segments[0].height == 2);
    REQUIRE_FALSE(segments[0].faint);
}

TEST_CASE("rectangle sweep matches pixels for routed cards", "[map]") {
    std::vector<link_card> cards;
    std::vector<link_request> requests;

    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 4; ++column) {
            const std::size_t index = cards.size();

            cards.push_back({60.0f * column + 10.0f, 80.0f * row + 10.0f, 40.0f,
                             30.0f, true, row == 2});

            if (column > 0) {
                requests.push_back({index - 1, index, row == 2});
            }

            if (row > 0) {
                requests.push_back({index - 4, index, row == 2});
            }
        }
    }

    for (const float scale : {0.6f, 1.0f, 2.4f}) {
        std::vector<link_card> view = cards;

        for (link_card &card : view) {
            card.x *= scale;
            card.y *= scale;
            card.width *= scale;
            card.height *= scale;
        }

        INFO("scale " + std::to_string(scale));
        check_equivalent(route_links(view, requests));
    }
}

TEST_CASE("rectangle sweep matches pixels for random routes", "[map]") {
    std::mt19937 generator(20261118);
    std::uniform_int_distribution<int> coordinate(0, 240);
    std::uniform_int_distribution<int> count(1, 6);
    std::uniform_int_distribution<int> choice(0, 1);

    for (int iteration = 0; iteration < 300; ++iteration) {
        std::vector<link_route> routes;

        for (int route_index = 0; route_index < count(generator);
             ++route_index) {
            link_route route;
            route.faint = choice(generator) != 0;

            link_anchor point{static_cast<float>(coordinate(generator)),
                              static_cast<float>(coordinate(generator))};

            route.points.push_back(point);

            for (int leg_index = 0; leg_index < count(generator); ++leg_index) {
                if (choice(generator) == 0) {
                    point.x = static_cast<float>(coordinate(generator));
                } else {
                    point.y = static_cast<float>(coordinate(generator));
                }

                route.points.push_back(point);
            }

            routes.push_back(route);
        }

        INFO("iteration " + std::to_string(iteration));
        check_equivalent(routes);
    }
}

TEST_CASE("twelve-card branch map shares row-pair trunks and side entry",
          "[map]") {
    const branch_fixture fixture = make_branch_fixture();

    const std::vector<link_route> routes =
        route_links(fixture.cards, fixture.requests);

    REQUIRE(routes.size() == 11);
    check_orthogonal(routes);
    check_avoids_other_cards(fixture, routes);
    check_equivalent(routes);

    std::set<float> upper_trunks;

    for (std::size_t i = 0; i < 7; ++i) {
        const link_route &route = routes[i];
        REQUIRE(route.points.size() == 4);
        REQUIRE(route.points[0].x == fixture.cards[i].x + 75.0f);
        REQUIRE(route.points[0].y == 180.0f);
        REQUIRE(route.points[1].x == route.points[0].x);
        REQUIRE(route.points[1].y == 270.0f);
        REQUIRE(route.points[2].y == 270.0f);
        REQUIRE(route.points[3].x == 610.0f);
        REQUIRE(route.points[3].y == 360.0f);
        upper_trunks.insert(route.points[1].y);
    }

    REQUIRE(upper_trunks.size() == 1);

    for (std::size_t i = 7; i < 9; ++i) {
        const link_route &route = routes[i];
        const link_card &lower = fixture.cards[fixture.requests[i].to];
        REQUIRE(route.points.size() == 4);
        REQUIRE(route.points[0].x == 610.0f);
        REQUIRE(route.points[0].y == 460.0f);
        REQUIRE(route.points[1].x == 610.0f);
        REQUIRE(route.points[1].y == 550.0f);
        REQUIRE(route.points[2].y == 550.0f);
        REQUIRE(route.points[3].x == lower.x + 90.0f);
        REQUIRE(route.points[3].y == lower.y);
    }

    INFO("same-row central entrance route");

    check_points(routes[9], {{700.0f, 410.0f},
                             {750.0f, 410.0f},
                             {750.0f, 460.0f},
                             {800.0f, 460.0f}});

    INFO("punishment to passage route");

    check_points(routes[10],
                 {{1140.0f, 590.0f}, {1140.0f, 710.0f}, {220.0f, 710.0f}});

    const std::vector<link_segment> segments = build_segments(routes);

    for (std::size_t i = 0; i < segments.size(); ++i) {
        for (std::size_t j = i + 1; j < segments.size(); ++j) {
            REQUIRE_FALSE(overlaps(segments[i], segments[j]));
        }
    }
}

TEST_CASE("hidden non-ghost cards do not join or bridge visual rows", "[map]") {
    const branch_fixture fixture = make_branch_fixture();

    const std::vector<link_route> baseline =
        route_links(fixture.cards, fixture.requests);

    std::vector<link_card> cards = fixture.cards;
    std::vector<link_request> requests = fixture.requests;
    cards.push_back({500.0f, 180.0f, 180.0f, 100.0f, false, false});
    cards.push_back({500.0f, 460.0f, 180.0f, 100.0f, false, false});
    requests.push_back({7, 12, false});
    requests.push_back({13, 9, false});

    REQUIRE(canonical(build_segments(route_links(cards, requests))) ==
            canonical(build_segments(baseline)));
}

TEST_CASE("misaligned same-row links stay orthogonal at both ports", "[map]") {
    const link_card left{100.0f, 100.0f, 160.0f, 96.0f, true, false};
    const link_card right{600.0f, 140.0f, 160.0f, 96.0f, true, false};

    for (const std::vector<link_route> &routes :
         {std::vector<link_route>{route_link(left, right, false)},
          route_links({left, right}, {{0, 1, false}})}) {
        REQUIRE(routes.size() == 1);
        const link_route &route = routes[0];
        REQUIRE(route.points.size() == 4);
        REQUIRE(route.points[0].x == 260.0f);
        REQUIRE(route.points[0].y == 148.0f);
        REQUIRE(route.points[1].x == 430.0f);
        REQUIRE(route.points[2].y == 188.0f);
        REQUIRE(route.points[3].x == 600.0f);
        REQUIRE(route.points[3].y == 188.0f);
        check_orthogonal(routes);
        check_equivalent(routes);
    }
}

TEST_CASE("a trunk is independent of requests across the other row side",
          "[map]") {
    const link_card upper{400.0f, 100.0f, 160.0f, 96.0f, true, false};
    const link_card middle{500.0f, 400.0f, 160.0f, 96.0f, true, false};
    const link_card lower{800.0f, 700.0f, 160.0f, 96.0f, true, false};
    const std::vector<link_card> upper_cards{upper, middle};
    const std::vector<link_request> upper_requests{{0, 1, false}};

    const std::vector<link_route> upper_routes =
        route_links(upper_cards, upper_requests);

    REQUIRE(upper_routes.size() == 1);
    const link_route alone = upper_routes[0];
    const std::vector<link_card> cards{upper, middle, lower};
    const std::vector<link_request> requests{{0, 1, false}, {1, 2, false}};
    const std::vector<link_route> routes = route_links(cards, requests);
    REQUIRE(routes.size() == 2);

    check_points(routes[0], alone.points);
    REQUIRE(routes[0].points[1].y == 298.0f);
    REQUIRE(routes[1].points[1].y == 598.0f);
    check_orthogonal(routes);
    check_equivalent(routes);
}

TEST_CASE("orthogonal routes detour around a card straddling a trunk corner",
          "[map]") {
    const link_card upper{100.0f, 100.0f, 160.0f, 100.0f, true, false};
    const link_card lower{380.0f, 400.0f, 160.0f, 100.0f, true, false};
    const link_card obstacle{434.0f, 210.0f, 78.0f, 154.0f, true, false};
    const std::vector<link_card> cards{upper, lower, obstacle};
    const std::vector<link_route> routes = route_links(cards, {{0, 1, false}});

    REQUIRE(routes.size() == 1);
    const link_route &route = routes[0];

    REQUIRE(route.points.front().x == 180.0f);
    REQUIRE(route.points.front().y == 200.0f);
    REQUIRE(route.points.back().x == 460.0f);
    REQUIRE(route.points.back().y == 400.0f);
    check_orthogonal(routes);

    for (std::size_t i = 1; i < route.points.size(); ++i) {
        REQUIRE_FALSE(segment_enters_card(route.points[i - 1], route.points[i],
                                          obstacle));
    }

    check_equivalent(routes);
}

TEST_CASE("orthogonal routes detour around unrelated cards", "[map]") {
    const branch_fixture fixture = make_branch_fixture();
    std::vector<link_card> cards = fixture.cards;
    cards.push_back({330.0f, 240.0f, 120.0f, 60.0f, true, false});
    const std::vector<link_route> routes = route_links(cards, fixture.requests);

    for (std::size_t i = 0; i < 7; ++i) {
        INFO("upper route " << i);
        check_orthogonal({routes[i]});
    }

    for (std::size_t i = 0; i < 7; ++i) {
        for (std::size_t j = 1; j < routes[i].points.size(); ++j) {
            REQUIRE_FALSE(segment_enters_card(routes[i].points[j - 1],
                                              routes[i].points[j], cards[12]));
        }
    }

    check_equivalent(routes);
}

branch_fixture make_detour_fixture() {
    branch_fixture fixture;

    fixture.cards = {
        {59.0f, 36.0f, 128.0f, 82.0f, true, false},
        {59.0f, 228.0f, 128.0f, 82.0f, true, false},
        {1403.0f, 228.0f, 128.0f, 82.0f, true, false},
        {443.0f, 420.0f, 128.0f, 82.0f, true, false},
        {59.0f, 612.0f, 128.0f, 82.0f, true, false},
        {251.0f, 612.0f, 128.0f, 82.0f, true, false},
        {635.0f, 612.0f, 128.0f, 82.0f, true, true},
        {827.0f, 612.0f, 128.0f, 82.0f, true, false},
        {251.0f, 804.0f, 128.0f, 82.0f, true, false},
        {443.0f, 804.0f, 128.0f, 82.0f, true, false},
        {823.0f, 804.0f, 134.0f, 82.0f, true, false},
        {1019.0f, 804.0f, 128.0f, 82.0f, true, false},
        {443.0f, 996.0f, 128.0f, 82.0f, true, false},
        {-400.0f, 804.0f, 128.0f, 82.0f, true, false},
    };

    fixture.requests = {
        {0, 1, false},  {1, 2, false},   {1, 3, false},  {1, 4, false},
        {1, 5, false},  {3, 4, false},   {3, 5, false},  {3, 9, false},
        {6, 9, false},  {7, 10, false},  {8, 10, false}, {9, 10, false},
        {9, 12, false}, {10, 11, false}, {2, 12, false}, {12, 13, false}};

    return fixture;
}

TEST_CASE("a central card joins the upper trunk and a far branch enters the "
          "lower card's side",
          "[map]") {
    const branch_fixture fixture = make_detour_fixture();

    const std::vector<link_route> routes =
        route_links(fixture.cards, fixture.requests);

    REQUIRE(routes.size() == fixture.requests.size());
    check_orthogonal(routes);
    check_avoids_other_cards(fixture, routes, 10);
    check_equivalent(routes);

    const auto find = [&](std::size_t from,
                          std::size_t to) -> const link_route & {
        for (std::size_t i = 0; i < fixture.requests.size(); ++i) {
            if (fixture.requests[i].from == from &&
                fixture.requests[i].to == to) {
                return routes[i];
            }
        }

        FAIL("missing request");
    };

    INFO("central card joins the trunk above instead of drawing a second one");

    for (std::size_t i = 5; i < 7; ++i) {
        const link_route &route = routes[i];
        REQUIRE(route.points.size() == 4);
        REQUIRE(route.points[1].y == 461.0f);
        REQUIRE(route.points[2].y == 461.0f);
    }

    INFO("no stale trunk survives on either wrong row level");

    for (const link_route &route : routes) {
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            if (route.points[i].y == route.points[i - 1].y) {
                REQUIRE(route.points[i].y != 557.0f);
                REQUIRE(route.points[i].y != 941.0f);
            }
        }
    }

    INFO("far-left branch enters the bottom card from its facing side");

    check_points(find(12, 13),
                 {{443.0f, 1037.0f}, {-336.0f, 1037.0f}, {-336.0f, 886.0f}});

    INFO("same-row links run straight under the card drawn over them");

    const link_route &straight = find(8, 10);
    const link_card &covered = fixture.cards[9];

    check_points(straight, {{379.0f, 845.0f}, {823.0f, 845.0f}});

    REQUIRE(straight.points[0].y > covered.y);
    REQUIRE(straight.points[0].y < covered.y + covered.height);
    REQUIRE(straight.points[0].x < covered.x);
    REQUIRE(straight.points[1].x > covered.x + covered.width);
}
