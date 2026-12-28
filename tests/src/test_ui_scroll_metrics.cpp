#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"

namespace {
struct scroll_placement {
    manotete::engine::ui::widget_id id;
    float offset;
};

using manotete::engine::gpu::texture_none;
using manotete::engine::ui::draw_list;
using manotete::engine::ui::frame;
using manotete::engine::ui::point;
using manotete::engine::ui::rect;
using manotete::engine::ui::scroll_metrics;
using manotete::engine::ui::scroll_metrics_bar_y;
using manotete::engine::ui::scroll_metrics_drag_target;
using manotete::engine::ui::scroll_metrics_for;
using manotete::engine::ui::scrollbar_hit_rect;
using manotete::engine::ui::scrollbar_touch_overhang;
using manotete::engine::ui::scrollbar_touch_width;
using manotete::engine::ui::scrollbar_width;
using manotete::engine::ui::widget_id;
using manotete::engine::ui::widget_key;
using manotete::engine::ui::widget_state;

constexpr rect view_box{.x = 0.0F, .y = 0.0F, .w = 200.0F, .h = 300.0F};
constexpr float rows_height = 900.0F;

constexpr point past_edge{.x = 201.0F, .y = 150.0F};

constexpr point over_thumb{.x = 195.0F, .y = 150.0F};

constexpr point over_rows{.x = 100.0F, .y = 150.0F};
constexpr point lower_thumb{.x = 195.0F, .y = 220.0F};

constexpr point thumb_grip{.x = 195.0F, .y = 120.0F};

class scroll_metrics_fixture {
  public:
    static void attach_recorder(frame &frame, draw_list &draw) {
        draw.begin(texture_none);
        frame.attach({.draw = &draw});
    }

    static void place_scroll(frame &frame, const scroll_placement &placement) {
        widget_state &state = frame.state(placement.id);
        state.scroll = placement.offset;
        state.scroll_shown = placement.offset;
    }

    static void press_thumb(frame &frame) {
        frame.pointer().set_buttons({.pressed = true});
        frame.pointer().set_touch({.finger_down = true});
    }

    static float scroll_once(frame &frame, widget_id id, point where) {
        frame.pointer().set_mouse(where);
        return frame.scrolling().scroll_area(id, view_box, rows_height);
    }
};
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
        REQUIRE(band.x == metrics.track.x - 3.0F);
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
        const float bar_top = scroll_metrics_bar_y(metrics, 120.0F);

        REQUIRE(scroll_metrics_drag_target(metrics, bar_top) ==
                Catch::Approx(120.0F).margin(0.5));
    }
}

TEST_CASE("a scrollbar takes a finger and lets go only when it lifts", "[ui]") {
    draw_list draw;
    class frame frame;
    const widget_id id = widget_key("test-scroll");

    SECTION("a press on the track below the thumb pages down") {
        scroll_metrics_fixture::attach_recorder(frame, draw);
        scroll_metrics_fixture::press_thumb(frame);
        scroll_metrics_fixture::scroll_once(frame, id, past_edge);

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(frame.state(id).scroll == Catch::Approx(300.0F).margin(0.5));
    }

    SECTION("a press inside the thumb keeps its grip instead of jumping") {
        scroll_metrics_fixture::attach_recorder(frame, draw);

        scroll_metrics_fixture::place_scroll(frame,
                                             {.id = id, .offset = 300.0F});

        scroll_metrics_fixture::press_thumb(frame);

        const float held =
            scroll_metrics_fixture::scroll_once(frame, id, thumb_grip);

        REQUIRE(frame.state(id).dragging);
        REQUIRE(held == Catch::Approx(300.0F).margin(0.5));
    }

    SECTION("a press on the track above the thumb pages up") {
        scroll_metrics_fixture::attach_recorder(frame, draw);

        scroll_metrics_fixture::place_scroll(frame,
                                             {.id = id, .offset = 600.0F});

        frame.pointer().set_buttons({.pressed = true});

        scroll_metrics_fixture::scroll_once(frame, id,
                                            point{.x = 195.0F, .y = 80.0F});

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(frame.state(id).scroll == Catch::Approx(300.0F).margin(0.5));
    }

    SECTION("the same spot stays out of reach for a mouse") {
        scroll_metrics_fixture::attach_recorder(frame, draw);
        frame.pointer().set_buttons({.pressed = true});

        const float missed =
            scroll_metrics_fixture::scroll_once(frame, id, past_edge);

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(missed == 0.0F);
    }

    SECTION("a held thumb ignores the pan the same finger makes") {
        scroll_metrics_fixture::attach_recorder(frame, draw);

        scroll_metrics_fixture::place_scroll(frame,
                                             {.id = id, .offset = 300.0F});

        scroll_metrics_fixture::press_thumb(frame);

        const float grabbed =
            scroll_metrics_fixture::scroll_once(frame, id, over_thumb);

        frame.pointer().set_buttons({});

        frame.pointer().set_touch({
            .pan_delta = {.x = 0.0F, .y = -80.0F},
            .panning = true,
            .finger_down = true,
        });

        const float dragged =
            scroll_metrics_fixture::scroll_once(frame, id, over_thumb);

        REQUIRE(dragged == grabbed);
        REQUIRE(frame.state(id).dragging);
        REQUIRE(frame.focus().touch_capture() == id);
    }

    SECTION("a long press does not cut a drag the finger still holds") {
        scroll_metrics_fixture::attach_recorder(frame, draw);

        scroll_metrics_fixture::place_scroll(frame,
                                             {.id = id, .offset = 300.0F});

        scroll_metrics_fixture::press_thumb(frame);

        scroll_metrics_fixture::scroll_once(frame, id, over_thumb);

        frame.pointer().set_buttons({});
        frame.focus().set_pressed_id(0);

        frame.pointer().set_touch({
            .long_pressed = true,
            .suppress_click = true,
            .finger_down = true,
        });

        const float held =
            scroll_metrics_fixture::scroll_once(frame, id, lower_thumb);

        REQUIRE(frame.state(id).dragging);
        REQUIRE(frame.focus().touch_capture() == id);
        REQUIRE(held > 300.0F);
    }

    SECTION("the lift ends the drag and frees the finger") {
        scroll_metrics_fixture::attach_recorder(frame, draw);

        scroll_metrics_fixture::place_scroll(frame,
                                             {.id = id, .offset = 300.0F});

        scroll_metrics_fixture::press_thumb(frame);

        scroll_metrics_fixture::scroll_once(frame, id, over_thumb);

        frame.pointer().set_buttons({});

        frame.pointer().set_touch(
            {.long_pressed = true, .finger_released = true});

        frame.focus().set_pressed_id(0);
        frame.focus().set_touch_capture(0);

        scroll_metrics_fixture::scroll_once(frame, id, lower_thumb);

        REQUIRE_FALSE(frame.state(id).dragging);
        REQUIRE(frame.focus().touch_capture() == 0);
    }

    SECTION("a surface whose finger was taken leaves the pan to its holder") {
        scroll_metrics_fixture::attach_recorder(frame, draw);
        frame.pointer().set_touch({.finger_down = true});

        frame.pointer().set_touch({
            .pan_delta = {.x = 0.0F, .y = -40.0F},
            .panning = true,
            .finger_down = true,
        });

        frame.focus().set_touch_capture(widget_key("test-holder"));

        const float refused =
            scroll_metrics_fixture::scroll_once(frame, id, over_rows);

        REQUIRE(refused == 0.0F);

        frame.focus().set_touch_capture(0);

        const float scrolled =
            scroll_metrics_fixture::scroll_once(frame, id, over_rows);

        REQUIRE(scrolled == Catch::Approx(40.0F).margin(0.5));
    }
}
