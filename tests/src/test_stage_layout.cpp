#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mano/game/play/rules.h"
#include "mano/game/play/stage_motion.h"
#include "mano/game/ui/stage_sprite_layout.h"

namespace {

using Catch::Approx;

using mano::engine::ui::rect;
using mano::game::play::standing_x;
using mano::game::play::stage_motion::sprite_non_humanoid_aspect;
using mano::game::play::stage_motion::sprite_non_humanoid_height;
using mano::game::play::stage_motion::sprite_non_humanoid_width;
using mano::game::play::stage_motion::sprite_scale;
using mano::game::play::stage_motion::sprite_top_gap;
using mano::game::ui::stage_sprite_box;

} // namespace

TEST_CASE("standing positions follow the group size", "[play]") {
    REQUIRE(standing_x(0, 0) == Approx(0.5f));
    REQUIRE(standing_x(1, 0) == Approx(0.5f));
    REQUIRE(standing_x(1, 2) == Approx(0.5f));

    REQUIRE(standing_x(2, 0) == Approx(0.25f));
    REQUIRE(standing_x(2, 1) == Approx(0.75f));

    REQUIRE(standing_x(3, 0) == Approx(0.15f));
    REQUIRE(standing_x(3, 1) == Approx(0.5f));
    REQUIRE(standing_x(3, 2) == Approx(0.85f));
}

TEST_CASE("a humanoid sprite keeps the authored full height",
          "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};
    const rect box = stage_sprite_box(viewport, 0.5f, 0.5f);

    REQUIRE(box.h == Approx(1080.0f * sprite_scale));
    REQUIRE(box.y == Approx(1080.0f * sprite_top_gap));
    REQUIRE(box.w == Approx(box.h * 0.5f));
    REQUIRE(box.x + box.w * 0.5f == Approx(960.0f));
}

TEST_CASE("the humanoid threshold itself still counts as humanoid",
          "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};

    const rect box =
        stage_sprite_box(viewport, 0.5f, sprite_non_humanoid_aspect);

    REQUIRE(box.h == Approx(1080.0f * sprite_scale));
    REQUIRE(box.y == Approx(1080.0f * sprite_top_gap));
}

TEST_CASE("a wide sprite is fitted and centred vertically", "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};
    const rect box = stage_sprite_box(viewport, 0.5f, 2.0f);

    REQUIRE(box.h == Approx(1080.0f * sprite_non_humanoid_height));
    REQUIRE(box.w == Approx(box.h * 2.0f));
    REQUIRE(box.y == Approx((1080.0f - box.h) * 0.5f));
    REQUIRE(box.x + box.w * 0.5f == Approx(960.0f));
}

TEST_CASE("a very wide sprite never exceeds the viewport width",
          "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};
    const rect box = stage_sprite_box(viewport, 0.5f, 4.0f);

    REQUIRE(box.w == Approx(1920.0f * sprite_non_humanoid_width));
    REQUIRE(box.h == Approx(box.w / 4.0f));
    REQUIRE(box.y == Approx((1080.0f - box.h) * 0.5f));
}

TEST_CASE("the box is centred on the given midpoint", "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};

    const rect left = stage_sprite_box(viewport, 0.25f, 1.0f);
    const rect right = stage_sprite_box(viewport, 0.75f, 1.0f);

    REQUIRE(left.x + left.w * 0.5f == Approx(480.0f));
    REQUIRE(right.x + right.w * 0.5f == Approx(1440.0f));
    REQUIRE(left.w == Approx(right.w));
    REQUIRE(left.y == Approx(right.y));
}

TEST_CASE("a sprite without a usable ratio falls back to a square",
          "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};

    const rect box = stage_sprite_box(viewport, 0.5f, 0.0f);
    const rect square = stage_sprite_box(viewport, 0.5f, 1.0f);

    REQUIRE(box.w == Approx(square.w));
    REQUIRE(box.h == Approx(square.h));
    REQUIRE(box.x == Approx(square.x));
    REQUIRE(box.y == Approx(square.y));
}

TEST_CASE("a drawn bust and a whole picture land on opposite sides",
          "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1600.0f, 900.0f};

    const rect bust = stage_sprite_box(viewport, 0.5f, 777.0f / 1920.0f);
    const rect picture = stage_sprite_box(viewport, 0.5f, 1486.0f / 1920.0f);

    REQUIRE(bust.h == Approx(900.0f * sprite_scale));
    REQUIRE(picture.h == Approx(900.0f * sprite_non_humanoid_height));
    REQUIRE(picture.w < viewport.w);
    REQUIRE(picture.y == Approx((900.0f - picture.h) * 0.5f));
}
