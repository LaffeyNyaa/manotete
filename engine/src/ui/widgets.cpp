#include "manotete/engine/ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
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

    frame.approach(state.hover,
                   {.target = hot ? 1.0F : 0.0F, .speed = hover_speed});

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

    color face = theme::control;
    color line = theme::border;
    color text = theme::body_text;

    if (style.primary) {
        face = face_color(
            {
                .rest = theme::primary,
                .hover = theme::primary_hover,
                .lit = theme::primary,
                .press = theme::primary_press,
            },
            {.hover = state.hover, .press = state.press});

        line = face_color(
            {
                .rest = theme::border_strong,
                .hover = theme::border_primary_hover,
                .lit = theme::border_strong,
                .press = theme::border_strong,
            },
            {.hover = state.hover, .press = state.press});

        text = theme::on_primary;
    } else if (style.danger) {
        face = face_color(
            {
                .rest = theme::danger,
                .hover = theme::danger_hover,
                .lit = theme::danger,
                .press = theme::danger_press,
            },
            {.hover = state.hover, .press = state.press});

        line = face;
        text = theme::on_danger;
    } else {
        face = face_color(
            {
                .rest = theme::control,
                .hover = theme::control_hover,
                .lit = theme::control,
                .press = theme::control_press,
            },
            {.hover = state.hover, .press = state.press});

        line = face_color(
            {
                .rest = theme::border,
                .hover = theme::border_hover,
                .lit = theme::border,
                .press = theme::border_press,
            },
            {.hover = state.hover, .press = state.press});

        text = mix(theme::body_text, theme::body_text_hover, state.hover);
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

    label_centered(frame, box.inset(theme::stroke, 0.0F, theme::stroke, 0.0F),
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

    const color idle_face = face_color(
        {
            .rest = theme::control,
            .hover = theme::control_hover,
            .lit = theme::control,
            .press = theme::control_press,
        },
        {.hover = state.hover, .press = state.press});

    const color on_face = face_color(
        {
            .rest = theme::primary,
            .hover = theme::primary_hover,
            .lit = theme::primary,
            .press = theme::primary_press,
        },
        {.hover = state.hover, .press = state.press});

    color face = mix(idle_face, on_face, blend);

    const color idle_line =
        mix(theme::border, theme::border_hover, state.hover);

    const color on_line = face_color(
        {
            .rest = theme::border_strong,
            .hover = theme::border_primary_hover,
            .lit = theme::border_strong,
            .press = theme::border_strong,
        },
        {.hover = state.hover, .press = state.press});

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

bool slider(frame_state &frame, widget_id id, const rect &box, float &value,
            float minimum, float maximum) {
    widget_state &state = frame.state(id);
    const bool hot = frame.hot(box);
    const float track_height = 4.0F;
    const float thumb_size = 18.0F;
    const float thumb_radius = thumb_size * 0.5F;

    // The track spans the thumb centres, so the thumb stays inside the box at
    // both ends instead of overhanging the next control.
    const rect track{
        .x = box.x + thumb_radius,
        .y = box.y + ((box.h - track_height) * 0.5F),
        .w = std::max(0.0F, box.w - thumb_size),
        .h = track_height,
    };

    const float span = maximum - minimum;

    const float fraction =
        span > 0.0F ? std::clamp((value - minimum) / span, 0.0F, 1.0F) : 0.0F;

    const float thumb_x = track.x + (fraction * track.w);

    frame.approach(state.hover,
                   {.target = hot ? 1.0F : 0.0F, .speed = hover_speed});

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
                   {.target = held ? 1.0F : 0.0F, .speed = press_speed});

    bool changed = false;

    if (state.dragging) {
        frame.touch_capture = id;
    }

    if (state.dragging && track.w > 0.0F) {
        const float position =
            std::clamp((frame.mouse.x - track.x) / track.w, 0.0F, 1.0F);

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
        with_state(theme::blue, theme::blue_hover, theme::blue_press,
                   state.hover, state.press);

    frame.draw->fill_rounded(track, track_color,
                             uniform_corners(track_height * 0.5F));

    frame.draw->fill_rounded(
        {
            .x = track.x,
            .y = track.y,
            .w = std::max(0.0F, thumb_x - track.x - 1.0F),
            .h = track_height,
        },
        filled, uniform_corners(track_height * 0.5F));

    frame.draw->fill_rounded(
        {
            .x = thumb_x - thumb_radius,
            .y = box.y + ((box.h - thumb_size) * 0.5F),
            .w = thumb_size,
            .h = thumb_size,
        },
        with_state(rgb(0xF0F2F7), rgb(0xFFFFFF), rgb(0xC9CEDA), state.hover,
                   state.press),
        uniform_corners(thumb_size * 0.5F));

    return changed;
}

namespace {
/** How far a tab reaches past its glyphs. The strip paints no face and no
    stroke, so this padding is the only thing keeping a fingertip off the
    neighbouring tab; the underline tracks the text rather than the box. */
constexpr float tab_padding_x = 12.0F;

constexpr float tab_indicator_height = 2.0F;

/** How fast the underline chases the selected label. Position and width share
    one rate so the bar eases as one shape instead of letting one edge run ahead
    of the other. */
constexpr float tab_indicator_rate = 16.0F;

/** How close to its goal the underline counts as arrived. core::ease settles
    only far below one pixel, so the chase drags a visible tail; snapping the
    last sliver reads as the same place on screen. */
constexpr float tab_indicator_snap = 0.05F;
} // namespace

int tab_strip(frame_state &frame, widget_id id, const rect &row, int selected,
              std::span<const std::string_view> labels, float gap) {
    if (labels.empty()) {
        return -1;
    }

    widget_state &strip = frame.state(id);

    const auto count = static_cast<float>(labels.size());

    const text_style style =
        make_text_style(theme::body_size, theme::body_text, text_align::Left);

    std::vector<float> text_widths(labels.size());

    float wanted = gap * (count - 1.0F);

    for (std::size_t index = 0; index < labels.size(); ++index) {
        text_widths.at(index) =
            frame.text->measure(labels.subspan(index, 1).front(), style);

        wanted += text_widths.at(index) + (tab_padding_x * 2.0F);
    }

    const float equal = (row.w - (gap * (count - 1.0F))) / count;

    const bool fitted = wanted <= row.w || equal <= 0.0F;

    const float slice = fitted ? 0.0F : equal;

    float goal_x = row.x;
    float goal_w = 0.0F;
    float x = row.x;
    int picked = -1;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float text_width = text_widths.at(index);

        const rect box{
            .x = x,
            .y = row.y,
            .w = fitted ? text_width + (tab_padding_x * 2.0F) : slice,
            .h = row.h,
        };

        const widget_id item_id =
            (id * 31U) + static_cast<widget_id>(index) + 1U;

        widget_state &state = frame.state(item_id);

        const bool chosen = std::cmp_equal(selected, index);

        const bool activated = pressable(frame, item_id, box, state, true);

        const float blend = approach_select(frame, state, chosen);

        if (chosen) {
            goal_x = box.x + ((box.w - text_width) * 0.5F);
            goal_w = text_width;
        }

        const color label = text_color(
            {
                .rest = theme::secondary,
                .hover = theme::body_text,
                .lit = theme::body_text_hover,
            },
            {.hover = state.hover, .select = blend, .press = state.press});

        label_centered(frame, box, labels.subspan(index, 1).front(),
                       theme::body_size, label);

        if (activated && picked < 0) {
            picked = static_cast<int>(index);
        }

        x = box.right() + gap;
    }

    if (!strip.indicator_known) {
        strip.indicator_x = goal_x;
        strip.indicator_w = goal_w;
        strip.indicator_known = true;
    } else {
        strip.indicator_x = engine::core::ease(strip.indicator_x, goal_x,
                                               frame.dt, tab_indicator_rate);

        if (std::fabs(strip.indicator_x - goal_x) < tab_indicator_snap) {
            strip.indicator_x = goal_x;
        }

        strip.indicator_w = engine::core::ease(strip.indicator_w, goal_w,
                                               frame.dt, tab_indicator_rate);

        if (std::fabs(strip.indicator_w - goal_w) < tab_indicator_snap) {
            strip.indicator_w = goal_w;
        }
    }

    if (strip.indicator_w > 0.0F) {
        frame.draw->fill_rounded(
            {
                .x = strip.indicator_x,
                .y = row.bottom() - tab_indicator_height,
                .w = strip.indicator_w,
                .h = tab_indicator_height,
            },
            theme::body_text, uniform_corners(tab_indicator_height * 0.5F));
    }

    return picked;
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
