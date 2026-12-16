#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/stage_sprite_layout.h"

namespace {
using Catch::Approx;

using manotete::engine::ui::rect;
using manotete::game::play::expression_humanoid;
using manotete::game::play::player;
using manotete::game::play::script_actor_slot;
using manotete::game::play::standing_x;
using manotete::game::play::stage_motion::sprite_non_humanoid_height;
using manotete::game::play::stage_motion::sprite_non_humanoid_width;
using manotete::game::play::stage_motion::sprite_scale;
using manotete::game::play::stage_motion::sprite_top_gap;
using manotete::game::ui::stage_sprite_box;
} // namespace

TEST_CASE("standing_x widens with the group size", "[play]") {
    SECTION("a lone character stands centred wherever it sits") {
        REQUIRE(standing_x({0, 0}) == Approx(0.5F));
        REQUIRE(standing_x({1, 0}) == Approx(0.5F));
        REQUIRE(standing_x({1, 2}) == Approx(0.5F));
    }

    SECTION("a pair stands at the quarter marks") {
        REQUIRE(standing_x({2, 0}) == Approx(0.25F));
        REQUIRE(standing_x({2, 1}) == Approx(0.75F));
    }

    SECTION("a trio stands left, centre and right") {
        REQUIRE(standing_x({3, 0}) == Approx(0.15F));
        REQUIRE(standing_x({3, 1}) == Approx(0.5F));
        REQUIRE(standing_x({3, 2}) == Approx(0.85F));
    }
}

TEST_CASE("script_actor_slot names the side a script position stands on",
          "[play]") {
    SECTION("a trio maps left, centre and right onto its slots") {
        REQUIRE(script_actor_slot({3, 0}) == 1);
        REQUIRE(script_actor_slot({3, 1}) == 0);
        REQUIRE(script_actor_slot({3, 2}) == 2);
    }

    SECTION("a pair folds its positions onto the two slots") {
        REQUIRE(script_actor_slot({2, 0}) == 0);
        REQUIRE(script_actor_slot({2, 1}) == 0);
        REQUIRE(script_actor_slot({2, 2}) == 1);
    }

    SECTION("an out of range or empty group falls back to the centre slot") {
        REQUIRE(script_actor_slot({3, -4}) == 1);
        REQUIRE(script_actor_slot({3, 9}) == 2);
        REQUIRE(script_actor_slot({1, 2}) == 1);
        REQUIRE(script_actor_slot({0, 0}) == 0);
    }
}

TEST_CASE("expression_humanoid reads the framing of the drawn expression",
          "[play]") {
    player target;

    target.character.humanoid = true;

    target.character.expressions = {
        {.name = "bust", .rel = "", .path = "", .non_humanoid = false},
        {.name = "object", .rel = "", .path = "", .non_humanoid = true},
    };

    SECTION("each expression names its own framing") {
        REQUIRE(expression_humanoid(target, 0));
        REQUIRE_FALSE(expression_humanoid(target, 1));
    }

    SECTION("a stale index reads the clamped entry the stage draws") {
        REQUIRE_FALSE(expression_humanoid(target, 7));
    }

    SECTION("an empty list falls back to the legacy character flag") {
        target.character.expressions.clear();

        REQUIRE(expression_humanoid(target, 0));

        target.character.humanoid = false;
        REQUIRE_FALSE(expression_humanoid(target, 0));
    }
}

TEST_CASE("stage_sprite_box keeps the authored ratio and centres the sprite",
          "[play]") {
    SECTION("a humanoid sprite fills the stage height at its ratio") {
        const rect viewport{.x = 0.0F, .y = 0.0F, .w = 1920.0F, .h = 1080.0F};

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
        const rect viewport{.x = 0.0F, .y = 0.0F, .w = 1920.0F, .h = 1080.0F};

        const rect narrow = stage_sprite_box(
            viewport, {.center_x = 0.5F, .aspect = 0.4F}, false);

        const float fitted = 1080.0F * sprite_non_humanoid_height;
        REQUIRE(narrow.h == Approx(fitted));
        REQUIRE(narrow.w == Approx(fitted * 0.4F));
        REQUIRE(narrow.y == Approx((1080.0F - fitted) * 0.5F));
        REQUIRE((narrow.x + (narrow.w * 0.5F)) == Approx(960.0F));
    }

    SECTION("a wide sprite is bounded by the stage width") {
        const rect viewport{.x = 0.0F, .y = 0.0F, .w = 1920.0F, .h = 1080.0F};

        const rect wide = stage_sprite_box(
            viewport, {.center_x = 0.5F, .aspect = 4.0F}, false);

        REQUIRE(wide.w == Approx(1920.0F * sprite_non_humanoid_width));
        REQUIRE(wide.h == Approx(wide.w / 4.0F));
        REQUIRE(wide.y == Approx((1080.0F - wide.h) * 0.5F));
    }
}
