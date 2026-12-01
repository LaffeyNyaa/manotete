#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mano/engine/ui/scale_policy.h"

namespace {

using Catch::Approx;

using mano::engine::ui::target_ui_scale;
using mano::engine::ui::ui_scale_max;
using mano::engine::ui::ui_scale_min;

} // namespace

TEST_CASE("target_ui_scale keeps the dp viewport near the reference size",
          "[ui]") {
    REQUIRE(target_ui_scale(1280, 720) == Approx(1.0f).epsilon(1e-5f));
    REQUIRE(target_ui_scale(2560, 1440) == Approx(2.0f).epsilon(1e-5f));
    REQUIRE(target_ui_scale(3840, 2160) == Approx(3.0f).epsilon(1e-5f));

    REQUIRE(target_ui_scale(640, 360) == Approx(ui_scale_min).epsilon(1e-5f));
    REQUIRE(target_ui_scale(7680, 4320) == Approx(ui_scale_max).epsilon(1e-5f));

    REQUIRE(target_ui_scale(3840, 1440) == Approx(2.0f).epsilon(1e-5f));
    REQUIRE(target_ui_scale(5120, 720) == Approx(1.0f).epsilon(1e-5f));

    REQUIRE(target_ui_scale(0, 720) == Approx(1.0f).epsilon(1e-5f));
    REQUIRE(target_ui_scale(1280, 0) == Approx(1.0f).epsilon(1e-5f));
    REQUIRE(target_ui_scale(-1920, -1080) == Approx(1.0f).epsilon(1e-5f));
}
