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

constexpr float origin_x = 100.0F;
constexpr float origin_y = 100.0F;
constexpr float row_width = 120.0F;
constexpr float row_height = 80.0F;

/// Where a fixture card sits on the map canvas. Bundled so two coordinates
/// cannot trade places at a call.
struct card_place {
    float x = 0.0F;
    float y = 0.0F;
    float width = 160.0F;
    float height = 96.0F;
};

link_card card_at(const card_place &place, bool ghost = false) {
    return {
        .x = place.x,
        .y = place.y,
        .width = place.width,
        .height = place.height,
        .visible = true,
        .ghost = ghost,
    };
}

link_card row_card(float x, float y) {
    return card_at({.x = x, .y = y, .width = row_width, .height = row_height});
}

link_route leg(float x0, float y0, float x1, float y1) {
    return {
        .points = {{.x = x0, .y = y0}, {.x = x1, .y = y1}},
        .faint = false,
    };
}

bool overlaps(const link_segment &a, const link_segment &b) {
    return a.left < b.left + b.width && b.left < a.left + a.width &&
           a.top < b.top + b.height && b.top < a.top + a.height;
}

map linked_level() {
    map level;
    level.scene_add("a", {.position = {0.0F, floor_height, 0.0F}, .yaw = 0.0F});
    level.scene_add("b", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
    level.scenes.at(0).add_adjacent(1);
    return level;
}
} // namespace

TEST_CASE("map links route, rasterise and rebuild adjacency", "[map]") {
    const std::vector<link_card> linked_cards{
        card_at({.x = origin_x, .y = origin_y}, true),
        card_at({.x = 400.0F, .y = origin_y}),
    };

    map level = linked_level();
    const auto requests = link_requests(level, 0.0F, linked_cards);
    REQUIRE(requests.size() == 1);
    REQUIRE(requests.at(0).to == 1);
    REQUIRE(requests.at(0).faint);

    SECTION("side by side cards join their facing edges") {
        const link_card left = card_at({.x = origin_x, .y = origin_y});
        const link_card right = card_at({.x = 600.0F, .y = origin_y});
        const auto route = route_link(left, right, false);
        REQUIRE(route.points.size() == 2);
        REQUIRE(route.points.at(0).x == 260.0F);
        REQUIRE(route.points.at(0).y == 148.0F);
        REQUIRE(route.points.at(1).x == 600.0F);
        REQUIRE(route.points.at(1).y == 148.0F);
    }

    SECTION("a visual row shares one trunk across its pairs") {
        const std::vector<link_card> cards{
            row_card(origin_x, origin_y),
            row_card(300.0F, origin_y),
            row_card(500.0F, origin_y),
            row_card(140.0F, 400.0F),
        };

        const auto routes =
            route_links(cards, {
                                   {.from = 0, .to = 1, .faint = false},
                                   {.from = 0, .to = 3, .faint = false},
                               });

        REQUIRE(routes.size() == 2);
        REQUIRE(routes.at(0).points.at(1).y == 140.0F);
        REQUIRE(routes.at(1).points.size() == 4);
        REQUIRE(routes.at(1).points.at(1).y == routes.at(1).points.at(2).y);
    }

    SECTION("collinear legs merge and a long leg costs one stroke") {
        const auto merged = build_segments({
            leg(origin_x, origin_y, 200.0F, origin_y),
            leg(200.0F, origin_y, 300.0F, origin_y),
        });

        REQUIRE(merged.size() == 1);
        REQUIRE(merged.at(0).left == 100);
        REQUIRE(merged.at(0).width == 201);

        const auto long_leg =
            build_segments({leg(0.0F, 50000.0F, 1000000.0F, 50000.0F)});

        REQUIRE(long_leg.size() == 1);
        REQUIRE(long_leg.at(0).width == 1000001);
    }

    SECTION("a bend yields disjoint two pixel strokes") {
        const link_card upper = card_at({.x = origin_x, .y = origin_y});
        const link_card lower = card_at({.x = 600.0F, .y = 400.0F});
        const auto bent = build_segments({route_link(upper, lower, false)});

        REQUIRE(bent.size() == 3);

        for (std::size_t i = 0; i < bent.size(); ++i) {
            REQUIRE(std::min(bent.at(i).width, bent.at(i).height) == 2);
            REQUIRE_FALSE((bent.at(i).width == 2 && bent.at(i).height == 2));

            for (std::size_t j = i + 1; j < bent.size(); ++j) {
                REQUIRE_FALSE(overlaps(bent.at(i), bent.at(j)));
            }
        }
    }

    SECTION("link_requests rebuild the map adjacency") {
        std::vector<link_card> cards = linked_cards;
        cards.at(0).visible = false;
        REQUIRE(link_requests(level, 0.0F, cards).size() == 1);
        cards.at(0).visible = true;
        cards.at(0).ghost = false;
        REQUIRE(link_requests(level, 0.0F, cards).empty());
        level.scenes.at(0).adjacent.clear();
        level.scenes.at(1).add_adjacent(0);
        REQUIRE(link_requests(level, 0.0F, linked_cards).size() == 1);
    }
}
