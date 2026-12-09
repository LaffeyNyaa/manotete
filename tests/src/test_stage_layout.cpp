#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/stage_sprite_layout.h"

namespace {

using Catch::Approx;

using manotete::engine::ui::rect;
using manotete::game::play::script_actor_slot;
using manotete::game::play::standing_x;
using manotete::game::play::stage_motion::sprite_non_humanoid_height;
using manotete::game::play::stage_motion::sprite_non_humanoid_width;
using manotete::game::play::stage_motion::sprite_scale;
using manotete::game::play::stage_motion::sprite_top_gap;
using manotete::game::ui::stage_sprite_box;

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

TEST_CASE("a script actor stands on the side its position names", "[play]") {
    REQUIRE(script_actor_slot(3, 0) == 1);
    REQUIRE(script_actor_slot(3, 1) == 0);
    REQUIRE(script_actor_slot(3, 2) == 2);

    /** A pair has no center slot, so a stored center reads as its left side. */
    REQUIRE(script_actor_slot(2, 0) == 0);

    REQUIRE(script_actor_slot(2, 1) == 0);
    REQUIRE(script_actor_slot(2, 2) == 1);

    /** A stored position outside the trio clamps instead of reading past it. */
    REQUIRE(script_actor_slot(3, -4) == 1);

    REQUIRE(script_actor_slot(3, 9) == 2);

    REQUIRE(script_actor_slot(1, 2) == 1);
    REQUIRE(script_actor_slot(0, 0) == 0);
}

TEST_CASE("a humanoid sprite keeps the authored full height",
          "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};

    for (const float ratio : {0.5f, 2.0f}) {
        const rect box = stage_sprite_box(viewport, 0.5f, ratio, true);

        REQUIRE(box.h == Approx(1080.0f * sprite_scale));
        REQUIRE(box.y == Approx(1080.0f * sprite_top_gap));
        REQUIRE(box.w == Approx(box.h * ratio));
        REQUIRE(box.x + box.w * 0.5f == Approx(960.0f));
    }
}

TEST_CASE("a non-humanoid image is fitted and centred", "[play][sprite]") {
    const rect viewport{0.0f, 0.0f, 1920.0f, 1080.0f};

    const rect narrow = stage_sprite_box(viewport, 0.5f, 0.4f, false);
    REQUIRE(narrow.h == Approx(1080.0f * sprite_non_humanoid_height));
    REQUIRE(narrow.w == Approx(narrow.h * 0.4f));
    REQUIRE(narrow.y == Approx((1080.0f - narrow.h) * 0.5f));
    REQUIRE(narrow.x + narrow.w * 0.5f == Approx(960.0f));

    const rect wide = stage_sprite_box(viewport, 0.5f, 4.0f, false);
    REQUIRE(wide.w == Approx(1920.0f * sprite_non_humanoid_width));
    REQUIRE(wide.h == Approx(wide.w / 4.0f));
    REQUIRE(wide.y == Approx((1080.0f - wide.h) * 0.5f));
}
