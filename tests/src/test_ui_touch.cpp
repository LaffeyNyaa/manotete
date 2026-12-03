#include <catch2/catch_test_macros.hpp>

#include "mano/engine/ui/touch_input.h"

namespace {

using mano::engine::ui::point;
using mano::engine::ui::touch_gesture;
using mano::engine::ui::touch_detail::begin_frame;
using mano::engine::ui::touch_detail::cancel;
using mano::engine::ui::touch_detail::down;
using mano::engine::ui::touch_detail::move;
using mano::engine::ui::touch_detail::state;
using mano::engine::ui::touch_detail::up;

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

TEST_CASE("touch pinch reports scale and its moving midpoint", "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    down(value, 2, {200.0f, 100.0f}, 0);
    move(value, 1, {80.0f, 100.0f});
    move(value, 2, {220.0f, 100.0f});
    begin_frame(value, 50, output);

    REQUIRE(output.pinching);
    REQUIRE(output.suppress_click);
    REQUIRE(output.zoom_scale == 1.4f);
    REQUIRE(output.zoom_anchor.x == 150.0f);
    REQUIRE(output.zoom_anchor.y == 100.0f);

    up(value, 1);
    up(value, 2);
    begin_frame(value, 60, output);

    REQUIRE_FALSE(output.tap_pending);
    REQUIRE(output.suppress_click);
}

TEST_CASE("touch long press fires once and suppresses the release click",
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
}

TEST_CASE("touch movement cancels a pending long press", "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    begin_frame(value, 400, output);
    move(value, 1, {130.0f, 100.0f});
    begin_frame(value, 600, output);

    REQUIRE(output.panning);
    REQUIRE_FALSE(output.long_pressed);
}

TEST_CASE("touch cancellation never produces a tap", "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    cancel(value);
    begin_frame(value, 50, output);

    REQUIRE(value.count == 0);
    REQUIRE_FALSE(output.tap_pending);
    REQUIRE(output.suppress_click);
}

TEST_CASE("touch reports the finger only while it is on the screen",
          "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    begin_frame(value, 50, output);

    REQUIRE(output.finger_down);
    REQUIRE_FALSE(output.finger_released);

    begin_frame(value, 600, output);

    REQUIRE(output.long_pressed);
    REQUIRE(output.finger_down);
    REQUIRE_FALSE(output.finger_released);

    up(value, 1);
    begin_frame(value, 610, output);

    REQUIRE_FALSE(output.finger_down);
    REQUIRE(output.finger_released);

    begin_frame(value, 620, output);

    REQUIRE_FALSE(output.finger_down);
    REQUIRE_FALSE(output.finger_released);
}

TEST_CASE("a canceled touch reports its finger as released", "[ui][touch]") {
    state value;
    gesture output;
    down(value, 1, {100.0f, 100.0f}, 0);
    cancel(value);
    begin_frame(value, 50, output);

    REQUIRE_FALSE(output.finger_down);
    REQUIRE(output.finger_released);
}
