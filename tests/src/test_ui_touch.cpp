#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/touch_input.h"

namespace {
using manotete::engine::ui::touch_gesture;
using manotete::engine::ui::touch_state;
} // namespace

TEST_CASE("touch input separates taps, drags and long presses", "[ui][touch]") {
    SECTION("a tap below the threshold is not a drag") {
        touch_state value;
        touch_gesture output;
        value.down(1, {.x = 100.0F, .y = 100.0F}, 0);
        value.move(1, {.x = 104.0F, .y = 102.0F});
        value.begin_frame(50, output);
        REQUIRE_FALSE(output.panning);
        value.up(1);
        value.begin_frame(60, output);
        REQUIRE(output.tap_pending);
    }

    SECTION("a drag pans by the travelled delta and suppresses the click") {
        touch_state value;
        touch_gesture output;
        value.down(1, {.x = 100.0F, .y = 100.0F}, 0);
        value.move(1, {.x = 130.0F, .y = 120.0F});
        value.begin_frame(50, output);
        REQUIRE(output.panning);
        REQUIRE(output.pan_delta.x == 30.0F);
        value.up(1);
        value.begin_frame(70, output);
        REQUIRE(output.suppress_click);
    }

    SECTION("a long press fires once and movement cancels it") {
        touch_state value;
        touch_gesture output;
        value.down(1, {.x = 100.0F, .y = 100.0F}, 0);
        value.begin_frame(500, output);
        REQUIRE(output.long_pressed);
        value.begin_frame(700, output);
        REQUIRE_FALSE(output.long_pressed);
        value.up(1);
        value.down(1, {.x = 100.0F, .y = 100.0F}, 720);
        value.move(1, {.x = 130.0F, .y = 100.0F});
        value.begin_frame(1320, output);
        REQUIRE(output.panning);
        REQUIRE_FALSE(output.long_pressed);
    }
}
