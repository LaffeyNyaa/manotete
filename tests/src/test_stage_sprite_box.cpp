#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/stage_sprite_layout.h"

namespace {
using Catch::Approx;

using manotete::engine::ui::rect;
using manotete::game::play::stage_motion::sprite_non_humanoid_height;
using manotete::game::play::stage_motion::sprite_non_humanoid_width;
using manotete::game::play::stage_motion::sprite_scale;
using manotete::game::play::stage_motion::sprite_top_gap;
using manotete::game::ui::stage_sprite_box;

constexpr rect viewport{.x = 0.0F, .y = 0.0F, .w = 1920.0F, .h = 1080.0F};
} // namespace

TEST_CASE("stage_sprite_box keeps the authored ratio and centres the sprite",
          "[play]") {
    SECTION("a humanoid sprite fills the stage height at its ratio") {
        for (const float ratio : {0.5F, 2.0F}) {
            const rect box = stage_sprite_box(
                viewport, {.center_x = 0.5F, .aspect = ratio}, true);

            REQUIRE(box.h == Approx(1080.0F * sprite_scale));
            REQUIRE(box.y == Approx(1080.0F * sprite_top_gap));
            REQUIRE(box.w == Approx(box.h * ratio));
            REQUIRE((box.x + (box.w * 0.5F)) == Approx(960.0F));
        }
    }

    SECTION("a narrow sprite is fitted instead of filling the stage") {
        const rect narrow = stage_sprite_box(
            viewport, {.center_x = 0.5F, .aspect = 0.4F}, false);

        const float fitted = 1080.0F * sprite_non_humanoid_height;
        REQUIRE(narrow.h == Approx(fitted));
        REQUIRE(narrow.w == Approx(fitted * 0.4F));
        REQUIRE(narrow.y == Approx((1080.0F - fitted) * 0.5F));
        REQUIRE((narrow.x + (narrow.w * 0.5F)) == Approx(960.0F));
    }

    SECTION("a wide sprite is bounded by the stage width") {
        const rect wide = stage_sprite_box(
            viewport, {.center_x = 0.5F, .aspect = 4.0F}, false);

        REQUIRE(wide.w == Approx(1920.0F * sprite_non_humanoid_width));
        REQUIRE(wide.h == Approx(wide.w / 4.0F));
        REQUIRE(wide.y == Approx((1080.0F - wide.h) * 0.5F));
    }
}
