#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/touch_input.h"

namespace {

using manotete::engine::ui::touch_gesture;
using manotete::engine::ui::touch_detail::begin_frame;
using manotete::engine::ui::touch_detail::down;
using manotete::engine::ui::touch_detail::move;
using manotete::engine::ui::touch_detail::state;
using manotete::engine::ui::touch_detail::up;

using gesture = touch_gesture;

} // namespace

TEST_CASE("touch taps do not become drags below the threshold", "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    move(value, 1, {104.0f, 102.0f});
    begin_frame(value, 50, output);

    REQUIRE_FALSE(output.panning);
    REQUIRE_FALSE(output.suppress_click);

    up(value, 1);
    begin_frame(value, 60, output);

    REQUIRE(output.tap_pending);
    REQUIRE_FALSE(output.suppress_click);
}

TEST_CASE("touch drag pans only after the movement threshold", "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    move(value, 1, {130.0f, 120.0f});
    begin_frame(value, 50, output);

    REQUIRE(output.panning);
    REQUIRE(output.suppress_click);
    REQUIRE(output.pan_delta.x == 30.0f);
    REQUIRE(output.pan_delta.y == 20.0f);

    move(value, 1, {105.0f, 105.0f});
    begin_frame(value, 60, output);

    REQUIRE(output.pan_delta.x == -25.0f);
    REQUIRE(output.pan_delta.y == -15.0f);

    up(value, 1);
    begin_frame(value, 70, output);

    REQUIRE_FALSE(output.tap_pending);
    REQUIRE(output.suppress_click);
}

TEST_CASE("touch long press fires once and movement cancels it",
          "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    begin_frame(value, 499, output);

    REQUIRE_FALSE(output.long_pressed);

    begin_frame(value, 500, output);

    REQUIRE(output.long_pressed);
    REQUIRE(output.suppress_click);
    REQUIRE(output.long_press_position.x == 100.0f);
    REQUIRE(output.long_press_position.y == 100.0f);

    begin_frame(value, 700, output);

    REQUIRE_FALSE(output.long_pressed);

    up(value, 1);
    begin_frame(value, 710, output);

    REQUIRE_FALSE(output.tap_pending);
    REQUIRE(output.suppress_click);

    down(value, 1, {100.0f, 100.0f}, 720);
    begin_frame(value, 1120, output);
    move(value, 1, {130.0f, 100.0f});
    begin_frame(value, 1320, output);

    REQUIRE(output.panning);
    REQUIRE_FALSE(output.long_pressed);
}
