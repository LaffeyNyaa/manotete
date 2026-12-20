#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/scale_policy.h"

TEST_CASE("target_ui_scale trades a boosted size for readable text", "[ui]") {
    SECTION("the phone-tuned boost and ceiling keep their literals") {
        REQUIRE(manotete::engine::ui::ui_scale_boost == 1.15F);
        REQUIRE(manotete::engine::ui::ui_scale_max == 3.5F);
    }

    SECTION("the reference window takes the boost") {
        REQUIRE(
            manotete::engine::ui::target_ui_scale(1280, 720) ==
            Catch::Approx(manotete::engine::ui::ui_scale_boost).epsilon(0.001));
    }

    SECTION("a landscape phone takes the boosted reference ratio") {
        REQUIRE(manotete::engine::ui::target_ui_scale(2280, 1080) ==
                Catch::Approx(1.725F).epsilon(0.001));
    }

    SECTION("a small window stops at the floor") {
        REQUIRE(manotete::engine::ui::target_ui_scale(320, 180) ==
                manotete::engine::ui::ui_scale_min);
    }

    SECTION("a huge window stops at the ceiling") {
        REQUIRE(manotete::engine::ui::target_ui_scale(8000, 4500) ==
                manotete::engine::ui::ui_scale_max);
    }

    SECTION("a window with no pixels falls back to one") {
        REQUIRE(manotete::engine::ui::target_ui_scale(0, 0) == 1.0F);
        REQUIRE(manotete::engine::ui::target_ui_scale(-100, 400) == 1.0F);
    }
}
