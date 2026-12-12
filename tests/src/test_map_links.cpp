#include <algorithm>
#include <cstddef>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"
#include "manotete/game/ui/map_links.h"

namespace {
using namespace manotete::game::ui;
using manotete::game::data::floor_height;
using manotete::game::data::map;

bool overlaps(const link_segment &a, const link_segment &b) {
    return a.left < b.left + b.width && b.left < a.left + a.width &&
           a.top < b.top + b.height && b.top < a.top + a.height;
}

map linked_level() {
    map level;
    level.scene_add("a", {.position = {0.0f, floor_height, 0.0f}, .yaw = 0.0f});
    level.scene_add("b", {.position = {0.0f, 0.0f, 0.0f}, .yaw = 0.0f});
    level.scenes[0].add_adjacent(1);
    return level;
}
} // namespace

TEST_CASE("map links route, rasterise and rebuild adjacency", "[map]") {
    const std::vector<link_card> linked_cards{{.x = 100.0f,
                                               .y = 100.0f,
                                               .width = 160.0f,
                                               .height = 96.0f,
                                               .visible = true,
                                               .ghost = true},
                                              {.x = 400.0f,
                                               .y = 100.0f,
                                               .width = 160.0f,
                                               .height = 96.0f,
                                               .visible = true,
                                               .ghost = false}};

    map level = linked_level();
    const auto requests = link_requests(level, 0.0f, linked_cards);
    REQUIRE(requests.size() == 1);
    REQUIRE(requests[0].to == 1);
    REQUIRE(requests[0].faint);

    SECTION("side by side cards join their facing edges") {
        const link_card left{.x = 100.0f,
                             .y = 100.0f,
                             .width = 160.0f,
                             .height = 96.0f,
                             .visible = true,
                             .ghost = false};

        const link_card right{.x = 600.0f,
                              .y = 100.0f,
                              .width = 160.0f,
                              .height = 96.0f,
                              .visible = true,
                              .ghost = false};

        const auto route = route_link(left, right, false);
        REQUIRE(route.points.size() == 2);
        REQUIRE(route.points[0].x == 260.0f);
        REQUIRE(route.points[0].y == 148.0f);
        REQUIRE(route.points[1].x == 600.0f);
        REQUIRE(route.points[1].y == 148.0f);
    }

    SECTION("a visual row shares one trunk across its pairs") {
        const std::vector<link_card> cards{{.x = 100.0f,
                                            .y = 100.0f,
                                            .width = 120.0f,
                                            .height = 80.0f,
                                            .visible = true,
                                            .ghost = false},
                                           {.x = 300.0f,
                                            .y = 100.0f,
                                            .width = 120.0f,
                                            .height = 80.0f,
                                            .visible = true,
                                            .ghost = false},
                                           {.x = 500.0f,
                                            .y = 100.0f,
                                            .width = 120.0f,
                                            .height = 80.0f,
                                            .visible = true,
                                            .ghost = false},
                                           {.x = 140.0f,
                                            .y = 400.0f,
                                            .width = 120.0f,
                                            .height = 80.0f,
                                            .visible = true,
                                            .ghost = false}};

        const auto routes =
            route_links(cards, {{.from = 0, .to = 1, .faint = false},
                                {.from = 0, .to = 3, .faint = false}});

        REQUIRE(routes.size() == 2);
        REQUIRE(routes[0].points[1].y == 140.0f);
        REQUIRE(routes[1].points.size() == 4);
        REQUIRE(routes[1].points[1].y == routes[1].points[2].y);
    }

    SECTION("collinear legs merge and a long leg costs one stroke") {
        const auto merged =
            build_segments({{.points = {{.x = 100.0f, .y = 100.0f},
                                        {.x = 200.0f, .y = 100.0f}},
                             .faint = false},
                            {.points = {{.x = 200.0f, .y = 100.0f},
                                        {.x = 300.0f, .y = 100.0f}},
                             .faint = false}});

        REQUIRE(merged.size() == 1);
        REQUIRE(merged[0].left == 100);
        REQUIRE(merged[0].width == 201);

        const auto long_leg =
            build_segments({{.points = {{.x = 0.0f, .y = 50000.0f},
                                        {.x = 1000000.0f, .y = 50000.0f}},
                             .faint = false}});

        REQUIRE(long_leg.size() == 1);
        REQUIRE(long_leg[0].width == 1000001);
    }

    SECTION("a bend yields disjoint two pixel strokes") {
        const link_card upper{.x = 100.0f,
                              .y = 100.0f,
                              .width = 160.0f,
                              .height = 96.0f,
                              .visible = true,
                              .ghost = false};

        const link_card lower{.x = 600.0f,
                              .y = 400.0f,
                              .width = 160.0f,
                              .height = 96.0f,
                              .visible = true,
                              .ghost = false};

        const auto bent = build_segments({route_link(upper, lower, false)});

        REQUIRE(bent.size() == 3);

        for (std::size_t i = 0; i < bent.size(); ++i) {
            REQUIRE(std::min(bent[i].width, bent[i].height) == 2);
            REQUIRE_FALSE((bent[i].width == 2 && bent[i].height == 2));

            for (std::size_t j = i + 1; j < bent.size(); ++j) {
                REQUIRE_FALSE(overlaps(bent[i], bent[j]));
            }
        }
    }

    SECTION("link_requests rebuild the map adjacency") {
        std::vector<link_card> cards = linked_cards;
        cards[0].visible = false;
        REQUIRE(link_requests(level, 0.0f, cards).size() == 1);
        cards[0].visible = true;
        cards[0].ghost = false;
        REQUIRE(link_requests(level, 0.0f, cards).empty());
        level.scenes[0].adjacent.clear();
        level.scenes[1].add_adjacent(0);
        REQUIRE(link_requests(level, 0.0f, linked_cards).size() == 1);
    }
}
