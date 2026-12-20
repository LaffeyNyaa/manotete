#include <algorithm>

#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
/// The value range the thumb maps onto.
struct slider_range {
    float minimum = 0.0F;
    float maximum = 0.0F;
};

/// Everything the slider paints, measured once per frame: the thumb position is
/// derived from the value as it was on entry, so a drag shows up next frame and
/// the grab math below reads the same geometry the user saw.
struct slider_geometry {
    rect track;
    float thumb_x = 0.0F;
    float thumb_y = 0.0F;
    float thumb_size = 0.0F;
    float thumb_radius = 0.0F;
    float track_height = 0.0F;
};

constexpr float slider_track_height = 4.0F;
constexpr float slider_thumb_size = 18.0F;

slider_range make_range(float minimum, float maximum) {
    return slider_range{
        .minimum = minimum,
        .maximum = maximum,
    };
}

slider_geometry measure_slider(const rect &box, const slider_range &range,
                               float value) {
    // The track spans the thumb centres, so the thumb stays inside the box at
    // both ends instead of overhanging the next control.
    const rect track{
        .x = box.x + (slider_thumb_size * 0.5F),
        .y = box.y + ((box.h - slider_track_height) * 0.5F),
        .w = std::max(0.0F, box.w - slider_thumb_size),
        .h = slider_track_height,
    };

    const float span = range.maximum - range.minimum;

    const float fraction =
        span > 0.0F ? std::clamp((value - range.minimum) / span, 0.0F, 1.0F)
                    : 0.0F;

    return slider_geometry{
        .track = track,
        .thumb_x = track.x + (fraction * track.w),
        .thumb_y = box.y + ((box.h - slider_thumb_size) * 0.5F),
        .thumb_size = slider_thumb_size,
        .thumb_radius = slider_thumb_size * 0.5F,
        .track_height = slider_track_height,
    };
}

/// The grab latch, the press blend, the capture and the value write belong to
/// one rule and stay in one function: a thumb is held for as long as the
/// pointer is held rather than while a click is still pending, because a finger
/// dragging it moves far enough to suppress its own click and a latch keyed to
/// the press would drop the thumb mid-drag. The screen underneath still gets no
/// activation, since the release is what activates a control and a drag
/// suppresses it.
bool drive_slider(frame_state &frame, widget_id id, widget_state &state,
                  const slider_geometry &geometry, const slider_range &range,
                  bool hot, float &value) {
    approach_hover(frame, state, hot);

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        state.dragging = true;
    }

    if (state.dragging && !pointer_held(frame)) {
        state.dragging = false;
    }

    const bool held = state.dragging;

    frame.approach(state.press,
                   {.target = held ? 1.0F : 0.0F, .speed = press_speed});

    bool changed = false;

    if (state.dragging) {
        frame.touch_capture = id;
    }

    const float span = range.maximum - range.minimum;

    if (state.dragging && geometry.track.w > 0.0F) {
        const float position = std::clamp(
            (frame.mouse.x - geometry.track.x) / geometry.track.w, 0.0F, 1.0F);

        const float candidate = range.minimum + (position * span);

        if (candidate != value) {
            value = candidate;
            changed = true;
        }
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
    }

    return changed;
}

/// Three flat fills, each state blend applied exactly once and the press
/// landing last, so a held thumb still reads as pressed.
void paint_slider(frame_state &frame, const widget_state &state,
                  const slider_geometry &geometry) {
    const color track_rest = theme::control_hover;
    const color track_hover = theme::border_strong;
    const color track_press = theme::control_press;

    const color track_color = with_state(track_rest, track_hover, track_press,
                                         state.hover, state.press);

    const color filled =
        with_state(theme::blue, theme::blue_hover, theme::blue_press,
                   state.hover, state.press);

    frame.draw->fill_rounded(geometry.track, track_color,
                             uniform_corners(geometry.track_height * 0.5F));

    frame.draw->fill_rounded(
        {
            .x = geometry.track.x,
            .y = geometry.track.y,
            .w = std::max(0.0F, geometry.thumb_x - geometry.track.x - 1.0F),
            .h = geometry.track_height,
        },
        filled, uniform_corners(geometry.track_height * 0.5F));

    frame.draw->fill_rounded(
        {
            .x = geometry.thumb_x - geometry.thumb_radius,
            .y = geometry.thumb_y,
            .w = geometry.thumb_size,
            .h = geometry.thumb_size,
        },
        with_state(rgb(0xF0F2F7), rgb(0xFFFFFF), rgb(0xC9CEDA), state.hover,
                   state.press),
        uniform_corners(geometry.thumb_size * 0.5F));
}
} // namespace

bool slider(frame_state &frame, widget_id id, const rect &box, float &value,
            float minimum, float maximum) {
    widget_state &state = frame.state(id);
    const slider_range range = make_range(minimum, maximum);
    const slider_geometry geometry = measure_slider(box, range, value);
    const bool hot = frame.hot(box);

    const bool changed =
        drive_slider(frame, id, state, geometry, range, hot, value);

    paint_slider(frame, state, geometry);

    return changed;
}
} // namespace manotete::engine::ui
