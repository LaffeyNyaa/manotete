#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"

namespace {
using manotete::engine::gpu::texture_none;
using manotete::engine::ui::draw_list;
using manotete::engine::ui::frame_state;
using manotete::engine::ui::point;
using manotete::engine::ui::rect;
using manotete::engine::ui::scroll_area;
using manotete::engine::ui::widget_id;
using manotete::engine::ui::widget_key;
using manotete::engine::ui::widget_state;
using manotete::engine::ui::widget_detail::scroll_metrics;
using manotete::engine::ui::widget_detail::scroll_metrics_bar_y;
using manotete::engine::ui::widget_detail::scroll_metrics_drag_target;
using manotete::engine::ui::widget_detail::scroll_metrics_for;
using manotete::engine::ui::widget_detail::scrollbar_hit_rect;
using manotete::engine::ui::widget_detail::scrollbar_touch_overhang;
using manotete::engine::ui::widget_detail::scrollbar_touch_width;
using manotete::engine::ui::widget_detail::scrollbar_width;

constexpr rect view_box{.x = 0.0f, .y = 0.0f, .w = 200.0f, .h = 300.0f};
constexpr float rows_height = 900.0f;

/** One dp past the view's right edge: inside the band a finger gets and outside
    the one a mouse keeps. */
constexpr point past_edge{.x = 201.0f, .y = 150.0f};

/** A pointer over the drawn thumb, and one deep inside the scrolled rows. */
constexpr point over_thumb{.x = 195.0f, .y = 150.0f};

constexpr point over_rows{.x = 100.0f, .y = 150.0f};
constexpr point lower_thumb{.x = 195.0f, .y = 220.0f};

/** Near the top of the thumb as it sits at offset 300: a press here must hold
    that grip, not slide the thumb's center down to the pointer. */
constexpr point thumb_grip{.x = 195.0f, .y = 120.0f};

/** Gives the frame the recorder every scrolling surface clips its rows into, so
    a test drives a widget without a window behind it. */
void attach_recorder(frame_state &frame, draw_list &draw) {
    draw.begin(texture_none);
    frame.draw = &draw;
}

/** Advances one frame of the surface and returns the offset it paints, with the
    pointer resting at `where`. */
float scroll_once(frame_state &frame, widget_id id, point where) {
    frame.mouse = where;
    return scroll_area(frame, id, view_box, rows_height);
}
} // namespace

TEST_CASE("scrollbar geometry aligns its hit band with the view it guards",
          "[ui]") {
    const scroll_metrics metrics = scroll_metrics_for(view_box, rows_height);

    SECTION("the metrics carry the view the band is measured from") {
        const float maximum = rows_height - view_box.h;

        REQUIRE(metrics.view.x == view_box.x);
        REQUIRE(metrics.view.right() == view_box.right());
        REQUIRE(metrics.maximum == Catch::Approx(maximum));
    }

    SECTION("a mouse keeps the narrow band over the drawn bar") {
        const rect band = scrollbar_hit_rect(metrics, false);

        REQUIRE(band.w == scrollbar_width);
        REQUIRE(band.right() == view_box.right());
        REQUIRE(band.x == metrics.track.x - 3.0f);
        REQUIRE(band.y == metrics.track.y);
        REQUIRE(band.h == metrics.track.h);
    }

    SECTION("a finger gets a band wide enough to land in") {
        const rect band = scrollbar_hit_rect(metrics, true);
        const float outer = view_box.right() + scrollbar_touch_overhang;

        REQUIRE(band.w == scrollbar_touch_width);
        REQUIRE(band.right() == outer);
        REQUIRE(band.contains(past_edge));
        REQUIRE_FALSE(band.contains(over_rows));
    }

    SECTION("the drag target inverts the thumb's painted position") {
        const float bar_top = scroll_metrics_bar_y(metrics, 120.0f);

        REQUIRE(scroll_metrics_drag_target(metrics, bar_top) ==
                Catch::Approx(120.0f).margin(0.5));
    }
}

TEST_CASE("a scrollbar takes a finger and lets go only when it lifts", "[ui]") {
    draw_list draw;
    frame_state frame;
    const widget_id id = widget_key("test-scroll");

    SECTION("a press on the track below the thumb pages down") {
        attach_recorder(frame, draw);
        frame.mouse_pressed = true;
        frame.touch.finger_down = true;

        scroll_once(frame, id, past_edge);

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(frame.state(id).scroll == Catch::Approx(300.0f).margin(0.5));
    }

    SECTION("a press inside the thumb keeps its grip instead of jumping") {
        attach_recorder(frame, draw);
        widget_state &state = frame.state(id);

        state.scroll = 300.0f;
        state.scroll_shown = 300.0f;

        frame.mouse_pressed = true;

        const float held = scroll_once(frame, id, thumb_grip);

        REQUIRE(state.dragging);
        REQUIRE(held == Catch::Approx(300.0f).margin(0.5));
    }

    SECTION("a press on the track above the thumb pages up") {
        attach_recorder(frame, draw);
        widget_state &state = frame.state(id);

        state.scroll = 600.0f;
        state.scroll_shown = 600.0f;

        frame.mouse_pressed = true;

        scroll_once(frame, id, point{.x = 195.0f, .y = 80.0f});

        REQUIRE_FALSE(state.dragging);
        REQUIRE(state.scroll == Catch::Approx(300.0f).margin(0.5));
    }

    SECTION("the same spot stays out of reach for a mouse") {
        attach_recorder(frame, draw);
        frame.mouse_pressed = true;

        const float missed = scroll_once(frame, id, past_edge);

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(missed == 0.0f);
    }

    SECTION("a held thumb ignores the pan the same finger makes") {
        attach_recorder(frame, draw);
        widget_state &state = frame.state(id);

        state.scroll = 300.0f;
        state.scroll_shown = 300.0f;

        frame.mouse_pressed = true;
        frame.touch.finger_down = true;

        const float grabbed = scroll_once(frame, id, over_thumb);

        frame.mouse_pressed = false;
        frame.touch.panning = true;
        frame.touch.pan_delta = {.x = 0.0f, .y = -80.0f};

        const float dragged = scroll_once(frame, id, over_thumb);

        REQUIRE(dragged == grabbed);
        REQUIRE(frame.state(id).dragging);
        REQUIRE(frame.touch_capture == id);
    }

    SECTION("a long press does not cut a drag the finger still holds") {
        attach_recorder(frame, draw);
        widget_state &state = frame.state(id);

        state.scroll = 300.0f;
        state.scroll_shown = 300.0f;

        frame.mouse_pressed = true;
        frame.touch.finger_down = true;

        scroll_once(frame, id, over_thumb);

        frame.mouse_pressed = false;
        frame.pressed_id = 0;
        frame.touch.long_pressed = true;
        frame.touch.suppress_click = true;

        const float held = scroll_once(frame, id, lower_thumb);

        REQUIRE(frame.state(id).dragging);
        REQUIRE(frame.touch_capture == id);
        REQUIRE(held > 300.0f);
    }

    SECTION("the lift ends the drag and frees the finger") {
        attach_recorder(frame, draw);
        widget_state &state = frame.state(id);

        state.scroll = 300.0f;
        state.scroll_shown = 300.0f;

        frame.mouse_pressed = true;
        frame.touch.finger_down = true;

        scroll_once(frame, id, over_thumb);

        frame.mouse_pressed = false;
        frame.touch.finger_down = false;
        frame.touch.finger_released = true;
        frame.touch.long_pressed = true;
        frame.pressed_id = 0;
        frame.touch_capture = 0;

        scroll_once(frame, id, lower_thumb);

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(frame.touch_capture == 0);
    }

    SECTION("a surface whose finger was taken leaves the pan to its holder") {
        attach_recorder(frame, draw);
        frame.touch.finger_down = true;
        frame.touch.panning = true;
        frame.touch.pan_delta = {.x = 0.0f, .y = -40.0f};
        frame.touch_capture = widget_key("test-holder");

        const float refused = scroll_once(frame, id, over_rows);

        REQUIRE(refused == 0.0f);

        frame.touch_capture = 0;

        const float scrolled = scroll_once(frame, id, over_rows);

        REQUIRE(scrolled == Catch::Approx(40.0f).margin(0.5));
    }
}
