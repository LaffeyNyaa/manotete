#include "manotete/engine/ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string_view>

#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
using namespace widget_detail;

bool frame_state::approach(float &value, const glide &goal) const {
    if (value == goal.target) {
        return false;
    }

    const float step = dt * goal.speed;

    if (value < goal.target) {
        value = std::min(goal.target, value + step);
    } else {
        value = std::max(goal.target, value - step);
    }

    return true;
}

bool frame_state::consume_key(std::uint32_t keycode) {
    const auto found =
        std::ranges::find_if(keys, [keycode](const key_event &event) {
            return !event.repeat && event.keycode == keycode;
        });

    if (found == keys.end()) {
        return false;
    }

    keys.erase(found);
    return true;
}

float caret_opacity(frame_state &frame, widget_state &state, bool focused,
                    bool selecting, bool restart) {
    const float period = 1.0f;
    const float fade_speed = 5.0f;
    const float tau = 2.0f * std::numbers::pi_v<float>;

    if (!focused) {
        state.caret_focused = false;
        state.caret_phase = 0.0f;

        frame.approach(state.caret_opacity,
                       {.target = 0.0f, .speed = fade_speed});

        return state.caret_opacity;
    }

    if (!state.caret_focused) {
        state.caret_phase = 0.0f;
    }

    state.caret_focused = true;

    if (selecting || restart) {
        state.caret_phase = 0.0f;
        state.caret_opacity = 1.0f;
        return 1.0f;
    }

    state.caret_phase = std::fmod(state.caret_phase + frame.dt, period);

    const float target = 0.5f + (0.5f * std::cos(tau * state.caret_phase));

    state.caret_opacity = target;

    return state.caret_opacity;
}

bool caret_restart(const frame_state &frame) {
    return std::ranges::any_of(frame.keys, [](const key_event &key) {
        if (key.repeat) {
            return false;
        }
        switch (key.keycode) {
        case SDLK_LCTRL:
        case SDLK_RCTRL:
        case SDLK_LSHIFT:
        case SDLK_RSHIFT:
        case SDLK_LALT:
        case SDLK_RALT:
        case SDLK_LGUI:
        case SDLK_RGUI:
        case SDLK_MODE:
            return false;
        default:
            return true;
        }
    });
}

bool pressable(frame_state &frame, widget_id id, const rect &box,
               widget_state &state, bool enabled) {
    if (!state.enabled_known) {
        state.enabled = enabled ? 1.0f : 0.0f;
        state.enabled_known = true;
    }

    frame.approach(state.enabled,
                   {.target = enabled ? 1.0f : 0.0f, .speed = 6.5f});

    const bool hot = frame.hot(box) && enabled;

    frame.approach(state.hover,
                   {.target = hot ? 1.0f : 0.0f, .speed = hover_speed});

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, {
                                    .target = held && enabled ? 1.0f : 0.0f,
                                    .speed = press_speed,
                                });

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        // Only the control under the release may finish the click: a control in
        // a layer below can share the id, and stealing the release there would
        // leave the popup button dead while the hidden one pulses instead.
        if (!box.contains(frame.mouse)) {
            return false;
        }

        frame.pressed_id = 0;

        return hot;
    }

    return false;
}

bool button(frame_state &frame, widget_id id, const rect &box,
            std::string_view label, const button_style &style) {
    widget_state &state = frame.state(id);
    const bool activated = pressable(frame, id, box, state, !style.disabled);

    color face = theme::control;
    color line = theme::border;
    color text = theme::body_text;

    if (style.primary) {
        face = with_state(theme::accent, theme::accent_hover,
                          theme::accent_press, state.hover, state.press);

        line = face;
        text = theme::on_accent;
    } else if (style.danger) {
        const color danger_rest = theme::accent_deep;
        const color danger_hover = theme::accent_press;
        const color danger_press = theme::accent_deep;

        face = with_state(danger_rest, danger_hover, danger_press, state.hover,
                          state.press);

        line = theme::accent_deep;
        text = theme::body_text;
    } else {
        face = with_state(theme::control, theme::control_hover,
                          theme::control_press, state.hover, state.press);

        line = with_state(theme::border, theme::border_hover,
                          theme::border_press, state.hover, state.press);

        text = mix(theme::body_text, theme::body_text_hover, state.hover);
    }

    const float on = std::clamp(state.enabled, 0.0f, 1.0f);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);
    text = mix(theme::disabled_text, text, on);

    const float alpha = std::clamp(style.alpha, 0.0f, 1.0f);

    const corners radius = uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);
    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    label_centered(frame, box.inset(theme::stroke, 0.0f, theme::stroke, 0.0f),
                   label, style.font_size, text.scaled_alpha(alpha));

    return activated;
}

bool checkbox(frame_state &frame, widget_id id, const rect &box, bool checked,
              bool enabled, float opacity) {
    widget_state &state = frame.state(id);

    if (pressable(frame, id, box, state, enabled)) {
        checked = !checked;
    }

    const corners radius = uniform_corners(theme::control_radius);

    color face;

    if (!checked) {
        face = with_state(theme::control, theme::control_hover,
                          theme::control_press, state.hover, state.press);
    } else {
        face = with_state(theme::accent, theme::accent_hover,
                          theme::accent_press, state.hover, state.press);
    }

    color line = theme::border;

    if (checked) {
        line = face;
    }

    if (state.hover > 0.0f && !checked) {
        line = mix(theme::border, theme::border_hover, state.hover);
    }

    const float on = std::clamp(state.enabled, 0.0f, 1.0f);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);
    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    if (checked) {
        label_centered(frame, box, "\xE2\x88\x9A",
                       static_cast<int>(box.h * 0.66f),
                       mix(theme::disabled_text, theme::on_accent, on)
                           .scaled_alpha(alpha));
    }

    return checked;
}

bool slider(frame_state &frame, widget_id id, const rect &box, float &value,
            float minimum, float maximum) {
    widget_state &state = frame.state(id);
    const bool hot = frame.hot(box);
    const float track_height = 4.0f;
    const float thumb_size = 18.0f;
    const float thumb_radius = thumb_size * 0.5f;

    // The track spans the thumb centres, so the thumb stays inside the box at
    // both ends instead of overhanging the next control.
    const rect track{
        .x = box.x + thumb_radius,
        .y = box.y + ((box.h - track_height) * 0.5f),
        .w = std::max(0.0f, box.w - thumb_size),
        .h = track_height,
    };

    const float span = maximum - minimum;

    const float fraction =
        span > 0.0f ? std::clamp((value - minimum) / span, 0.0f, 1.0f) : 0.0f;

    const float thumb_x = track.x + (fraction * track.w);

    frame.approach(state.hover,
                   {.target = hot ? 1.0f : 0.0f, .speed = hover_speed});

    // The thumb is grabbed for as long as the pointer is held rather than while
    // a click is still pending: a finger dragging the thumb moves far enough to
    // suppress its own click, and a latch keyed to the press would drop the
    // thumb mid-drag. The screen underneath still gets no activation, because
    // the release is what activates a control and a drag suppresses it.
    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        state.dragging = true;
    }

    if (state.dragging && !pointer_held(frame)) {
        state.dragging = false;
    }

    const bool held = state.dragging;

    frame.approach(state.press,
                   {.target = held ? 1.0f : 0.0f, .speed = press_speed});

    bool changed = false;

    if (state.dragging) {
        frame.touch_capture = id;
    }

    if (state.dragging && track.w > 0.0f) {
        const float position =
            std::clamp((frame.mouse.x - track.x) / track.w, 0.0f, 1.0f);

        const float candidate = minimum + (position * span);

        if (candidate != value) {
            value = candidate;
            changed = true;
        }
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
    }

    const color track_rest = theme::control_hover;
    const color track_hover = theme::border_strong;
    const color track_press = theme::control_press;

    const color track_color = with_state(track_rest, track_hover, track_press,
                                         state.hover, state.press);

    const color filled =
        with_state(theme::accent, theme::accent_hover, theme::accent_press,
                   state.hover, state.press);

    frame.draw->fill_rounded(track, track_color,
                             uniform_corners(track_height * 0.5f));

    frame.draw->fill_rounded(
        {
            .x = track.x,
            .y = track.y,
            .w = std::max(0.0f, thumb_x - track.x - 1.0f),
            .h = track_height,
        },
        filled, uniform_corners(track_height * 0.5f));

    frame.draw->fill_rounded(
        {
            .x = thumb_x - thumb_radius,
            .y = box.y + ((box.h - thumb_size) * 0.5f),
            .w = thumb_size,
            .h = thumb_size,
        },
        with_state(rgb(0xE6E6EE), rgb(0xFFFFFF), rgb(0xB4B4C0), state.hover,
                   state.press),
        uniform_corners(thumb_size * 0.5f));

    return changed;
}

bool tab(frame_state &frame, widget_id id, const rect &box,
         std::string_view label, bool selected) {
    widget_state &state = frame.state(id);
    const bool activated = pressable(frame, id, box, state, true);
    const corners radius = uniform_corners(theme::control_radius);

    color face = theme::control;

    if (selected) {
        face = theme::tab_selected;
    } else {
        face = with_state(theme::control, theme::control_hover,
                          theme::control_press, state.hover, state.press);
    }

    const color line =
        selected ? theme::accent_soft
                 : with_state(theme::border, theme::border_hover,
                              theme::border_press, state.hover, state.press);

    frame.draw->fill_rounded(box, face, radius);
    frame.draw->stroke(box, line, radius, theme::stroke);

    label_centered(
        frame, box.inset(theme::stroke, 0.0f, theme::stroke, 0.0f), label, 18,
        selected ? theme::body_text_hover
                 : mix(theme::body_text, theme::body_text_hover, state.hover));

    if (selected) {
        frame.draw->fill_rounded(
            {
                .x = box.x + 8.0f,
                .y = box.bottom() - 3.0f,
                .w = box.w - 16.0f,
                .h = 3.0f,
            },
            theme::accent, uniform_corners(1.5f));
    }

    return activated;
}

float modal_alpha(float opacity) { return std::clamp(opacity, 0.0f, 1.0f); }

struct modal_scope::impl {
    frame_state *frame;
    bool blocking;
    bool saved;

    explicit impl(frame_state &target, float opacity, bool block_input)
        : frame(&target), blocking(block_input),
          saved(block_input ? target.interactive : true) {
        modal_backdrop(*frame, opacity);

        if (blocking) {
            frame->interactive = false;
        }
    }

    ~impl() {
        if (blocking) {
            frame->interactive = saved;
        }
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;
};

modal_scope::modal_scope(frame_state &frame, float opacity, bool block_input)
    : impl_(std::make_unique<impl>(frame, opacity, block_input)) {}

modal_scope::~modal_scope() = default;

namespace {
constexpr float panel_minimum_width = 240.0f;
constexpr float panel_minimum_height = 120.0f;
} // namespace

rect panel_box(const frame_state &frame, const panel_request &request) {
    const float margin = std::max(0.0f, request.margin);

    const float room_w =
        std::max(0.0f, static_cast<float>(frame.dp_width) - (margin * 2.0f));

    const float room_h =
        std::max(0.0f, static_cast<float>(frame.dp_height) - (margin * 2.0f));

    // A panel asks for a size; zero fills the room the margin leaves. Either
    // way it stays inside that room but keeps a floor, so an unusually narrow
    // or short viewport can never collapse it to a sliver.
    const float floor_w = std::min(panel_minimum_width, room_w);
    const float floor_h = std::min(panel_minimum_height, room_h);

    const float wanted_w =
        request.width > 0.0f ? std::min(request.width, room_w) : room_w;

    const float wanted_h =
        request.height > 0.0f ? std::min(request.height, room_h) : room_h;

    const float width = std::max(wanted_w, floor_w);
    const float height = std::max(wanted_h, floor_h);

    const float x = (static_cast<float>(frame.dp_width) - width) * 0.5f;
    const float y = (static_cast<float>(frame.dp_height) - height) * 0.5f;

    return {.x = x, .y = y, .w = width, .h = height};
}
} // namespace manotete::engine::ui
