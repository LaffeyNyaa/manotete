#include "manotete/engine/ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <ranges>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
/// The four faces and strokes a filled control blends between. A plain button
/// and an unchecked checkbox wear the same neutral pair, a primary button and
/// a checked checkbox the same primary pair, so the states can never drift
/// apart between the two widgets.
color neutral_face(const widget_state &state) {
    return face_color(
        {
            .rest = theme::control,
            .hover = theme::control_hover,
            .lit = theme::control,
            .press = theme::control_press,
        },
        {.hover = state.hover, .press = state.press});
}

color neutral_line(const widget_state &state) {
    return face_color(
        {
            .rest = theme::border,
            .hover = theme::border_hover,
            .lit = theme::border,
            .press = theme::border_press,
        },
        {.hover = state.hover, .press = state.press});
}

color primary_face(const widget_state &state) {
    return face_color(
        {
            .rest = theme::primary,
            .hover = theme::primary_hover,
            .lit = theme::primary,
            .press = theme::primary_press,
        },
        {.hover = state.hover, .press = state.press});
}

color primary_line(const widget_state &state) {
    return face_color(
        {
            .rest = theme::border_strong,
            .hover = theme::border_primary_hover,
            .lit = theme::border_strong,
            .press = theme::border_strong,
        },
        {.hover = state.hover, .press = state.press});
}

color danger_face(const widget_state &state) {
    return face_color(
        {
            .rest = theme::danger,
            .hover = theme::danger_hover,
            .lit = theme::danger,
            .press = theme::danger_press,
        },
        {.hover = state.hover, .press = state.press});
}
} // namespace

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
    const float period = 1.0F;
    const float fade_speed = 5.0F;
    const float tau = 2.0F * std::numbers::pi_v<float>;

    if (!focused) {
        state.caret_focused = false;
        state.caret_phase = 0.0F;

        frame.approach(state.caret_opacity,
                       {.target = 0.0F, .speed = fade_speed});

        return state.caret_opacity;
    }

    if (!state.caret_focused) {
        state.caret_phase = 0.0F;
    }

    state.caret_focused = true;

    if (selecting || restart) {
        state.caret_phase = 0.0F;
        state.caret_opacity = 1.0F;
        return 1.0F;
    }

    state.caret_phase = std::fmod(state.caret_phase + frame.dt, period);

    const float target = 0.5F + (0.5F * std::cos(tau * state.caret_phase));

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
        state.enabled = enabled ? 1.0F : 0.0F;
        state.enabled_known = true;
    }

    frame.approach(state.enabled,
                   {.target = enabled ? 1.0F : 0.0F, .speed = enable_speed});

    const bool hot = frame.hot(box) && enabled;

    approach_hover(frame, state, hot);

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
    }

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, {
                                    .target = held && enabled ? 1.0F : 0.0F,
                                    .speed = press_speed,
                                });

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

    color face = neutral_face(state);
    color line = neutral_line(state);
    color text = mix(theme::body_text, theme::body_text_hover, state.hover);

    if (style.primary) {
        face = primary_face(state);
        line = primary_line(state);
        text = theme::on_primary;
    } else if (style.danger) {
        face = danger_face(state);
        line = face;
        text = theme::on_danger;
    }

    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);
    text = mix(theme::disabled_text, text, on);

    const float alpha = std::clamp(style.alpha, 0.0F, 1.0F);
    const float face_alpha = std::clamp(style.face_alpha, 0.0F, 1.0F);

    const corners radius = uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(
        box, face.scaled_alpha(alpha).scaled_alpha(face_alpha), radius);

    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    label_centered(frame,
                   box.inset({.left = theme::stroke, .right = theme::stroke}),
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
    const float blend = approach_select(frame, state, checked);

    const color idle_face = neutral_face(state);
    const color on_face = primary_face(state);

    color face = mix(idle_face, on_face, blend);

    const color idle_line =
        mix(theme::border, theme::border_hover, state.hover);

    const color on_line = primary_line(state);

    color line = mix(idle_line, on_line, blend);

    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);

    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);
    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    if (blend > 0.01F) {
        label_centered(frame, box, "\xE2\x88\x9A",
                       static_cast<int>(box.h * 0.66F),
                       mix(theme::disabled_text, theme::body_text, on)
                           .scaled_alpha(alpha * blend));
    }

    return checked;
}

float modal_alpha(float opacity) { return std::clamp(opacity, 0.0F, 1.0F); }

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
constexpr float panel_minimum_width = 240.0F;
constexpr float panel_minimum_height = 120.0F;
} // namespace

rect panel_box(const frame_state &frame, const panel_request &request) {
    const float margin = std::max(0.0F, request.margin);

    const float room_w =
        std::max(0.0F, static_cast<float>(frame.dp_width) - (margin * 2.0F));

    const float room_h =
        std::max(0.0F, static_cast<float>(frame.dp_height) - (margin * 2.0F));

    // A panel asks for a size; zero fills the room the margin leaves. Either
    // way it stays inside that room but keeps a floor, so an unusually narrow
    // or short viewport can never collapse it to a sliver.
    const float floor_w = std::min(panel_minimum_width, room_w);
    const float floor_h = std::min(panel_minimum_height, room_h);

    const float wanted_w =
        request.width > 0.0F ? std::min(request.width, room_w) : room_w;

    const float wanted_h =
        request.height > 0.0F ? std::min(request.height, room_h) : room_h;

    const float width = std::max(wanted_w, floor_w);
    const float height = std::max(wanted_h, floor_h);

    const float x = (static_cast<float>(frame.dp_width) - width) * 0.5F;
    const float y = (static_cast<float>(frame.dp_height) - height) * 0.5F;

    return {.x = x, .y = y, .w = width, .h = height};
}
} // namespace manotete::engine::ui
