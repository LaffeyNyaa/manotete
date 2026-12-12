#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/touch_input.h"

namespace {
using manotete::engine::ui::touch_gesture;
using manotete::engine::ui::touch_detail::begin_frame;
using manotete::engine::ui::touch_detail::down;
using manotete::engine::ui::touch_detail::move;
using manotete::engine::ui::touch_detail::state;
using manotete::engine::ui::touch_detail::up;
} // namespace

TEST_CASE("touch input separates taps, drags and long presses", "[ui][touch]") {
    SECTION("a tap below the threshold is not a drag") {
        state value;
        touch_gesture output;
        down(value, 1, {.x = 100.0f, .y = 100.0f}, 0);
        move(value, 1, {.x = 104.0f, .y = 102.0f});
        begin_frame(value, 50, output);
        REQUIRE_FALSE(output.panning);
        up(value, 1);
        begin_frame(value, 60, output);
        REQUIRE(output.tap_pending);
    }

    SECTION("a drag pans by the travelled delta and suppresses the click") {
        state value;
        touch_gesture output;
        down(value, 1, {.x = 100.0f, .y = 100.0f}, 0);
        move(value, 1, {.x = 130.0f, .y = 120.0f});
        begin_frame(value, 50, output);
        REQUIRE(output.panning);
        REQUIRE(output.pan_delta.x == 30.0f);
        up(value, 1);
        begin_frame(value, 70, output);
        REQUIRE(output.suppress_click);
    }

    SECTION("a long press fires once and movement cancels it") {
        state value;
        touch_gesture output;
        down(value, 1, {.x = 100.0f, .y = 100.0f}, 0);
        begin_frame(value, 500, output);
        REQUIRE(output.long_pressed);
        begin_frame(value, 700, output);
        REQUIRE_FALSE(output.long_pressed);
        up(value, 1);
        down(value, 1, {.x = 100.0f, .y = 100.0f}, 720);
        move(value, 1, {.x = 130.0f, .y = 100.0f});
        begin_frame(value, 1320, output);
        REQUIRE(output.panning);
        REQUIRE_FALSE(output.long_pressed);
    }
}
