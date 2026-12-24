#include "manotete/engine/ui/button_widget.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string_view>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
using namespace widget_detail;

struct button_widget::impl {
    class frame *frame;
    surface_painter *painter;

    impl(class frame &target, surface_painter &surface)
        : frame(&target), painter(&surface) {}

    [[nodiscard]] static color neutral_face(const widget_state &state) {
        return widget_detail::face_color(
            {
                .rest = theme::control,
                .hover = theme::control_hover,
                .lit = theme::control,
                .press = theme::control_press,
            },
            {.hover = state.hover, .press = state.press});
    }

    [[nodiscard]] static color neutral_line(const widget_state &state) {
        return widget_detail::face_color(
            {
                .rest = theme::border,
                .hover = theme::border_hover,
                .lit = theme::border,
                .press = theme::border_press,
            },
            {.hover = state.hover, .press = state.press});
    }

    [[nodiscard]] static color primary_face(const widget_state &state) {
        return widget_detail::face_color(
            {
                .rest = theme::primary,
                .hover = theme::primary_hover,
                .lit = theme::primary,
                .press = theme::primary_press,
            },
            {.hover = state.hover, .press = state.press});
    }

    [[nodiscard]] static color primary_line(const widget_state &state) {
        return widget_detail::face_color(
            {
                .rest = theme::border_strong,
                .hover = theme::border_primary_hover,
                .lit = theme::border_strong,
                .press = theme::border_strong,
            },
            {.hover = state.hover, .press = state.press});
    }

    [[nodiscard]] static color danger_face(const widget_state &state) {
        return widget_detail::face_color(
            {
                .rest = theme::danger,
                .hover = theme::danger_hover,
                .lit = theme::danger,
                .press = theme::danger_press,
            },
            {.hover = state.hover, .press = state.press});
    }

    struct slider_geometry {
        rect track;
        float thumb_x = 0.0F;
        float thumb_y = 0.0F;
        float thumb_size = 0.0F;
        float thumb_radius = 0.0F;
        float track_height = 0.0F;
    };

    [[nodiscard]] static slider_geometry
    measure_slider(const rect &box, const slider_range &range, float value) {
        constexpr float slider_track_height = 4.0F;
        constexpr float slider_thumb_size = 18.0F;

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

    /// The grab latch, the press blend, the capture and the value write belong
    /// to one rule and stay in one function: a thumb is held for as long as the
    /// pointer is held rather than while a click is still pending, because a
    /// finger dragging it moves far enough to suppress its own click.
    bool drive_slider(widget_id id, widget_state &state,
                      const slider_geometry &geometry, bool hot,
                      const slider_range &range, float &value) const {
        frame->approach(state.hover, {
                                         .target = hot ? 1.0F : 0.0F,
                                         .speed = widget_detail::hover_speed,
                                     });

        const auto buttons = frame->pointer().buttons();

        if (hot && buttons.pressed && frame->focus().pressed_id() == 0) {
            frame->focus().set_pressed_id(id);
            state.dragging = true;
        }

        if (state.dragging &&
            !(buttons.down || frame->pointer().touch().finger_down)) {
            state.dragging = false;
        }

        frame->approach(state.press, {
                                         .target = state.dragging ? 1.0F : 0.0F,
                                         .speed = widget_detail::press_speed,
                                     });

        bool changed = false;

        if (state.dragging) {
            frame->focus().set_touch_capture(id);
        }

        const float span = range.maximum - range.minimum;

        if (state.dragging && geometry.track.w > 0.0F) {
            const float position =
                std::clamp((frame->pointer().mouse().x - geometry.track.x) /
                               geometry.track.w,
                           0.0F, 1.0F);

            const float candidate = range.minimum + (position * span);

            if (candidate != value) {
                value = candidate;
                changed = true;
            }
        }

        if (buttons.released && frame->focus().pressed_id() == id) {
            frame->focus().set_pressed_id(0);
        }

        return changed;
    }

    /// Three flat fills, each state blend applied exactly once and the press
    /// landing last, so a held thumb still reads as pressed.
    void paint_slider(const widget_state &state,
                      const slider_geometry &geometry) const {
        const color track_rest = theme::control_hover;
        const color track_hover = theme::border_strong;
        const color track_press = theme::control_press;

        const color track_color = widget_detail::with_state(
            track_rest, track_hover, track_press, state.hover, state.press);

        const color filled = widget_detail::with_state(
            theme::blue, theme::blue_hover, theme::blue_press, state.hover,
            state.press);

        painter->draw().fill_rounded(
            geometry.track, track_color,
            uniform_corners(geometry.track_height * 0.5F));

        painter->draw().fill_rounded(
            {
                .x = geometry.track.x,
                .y = geometry.track.y,
                .w = std::max(0.0F, geometry.thumb_x - geometry.track.x - 1.0F),
                .h = geometry.track_height,
            },
            filled, uniform_corners(geometry.track_height * 0.5F));

        painter->draw().fill_rounded(
            {
                .x = geometry.thumb_x - geometry.thumb_radius,
                .y = geometry.thumb_y,
                .w = geometry.thumb_size,
                .h = geometry.thumb_size,
            },
            widget_detail::with_state(rgb(0xF0F2F7), rgb(0xFFFFFF),
                                      rgb(0xC9CEDA), state.hover, state.press),
            uniform_corners(geometry.thumb_size * 0.5F));
    }
};

button_widget::button_widget(frame &target, surface_painter &painter)
    : widget_base(target, painter),
      impl_(std::make_unique<impl>(target, painter)) {}

button_widget::~button_widget() = default;

bool button_widget::button(widget_id id, const rect &box,
                           std::string_view label, const button_style &style) {
    widget_state &state = frame_.state(id);
    const bool activated = pressable(id, box, state, !style.disabled);

    color face = impl::neutral_face(state);
    color line = impl::neutral_line(state);
    color text = mix(theme::body_text, theme::body_text_hover, state.hover);

    if (style.primary) {
        face = impl::primary_face(state);
        line = impl::primary_line(state);
        text = theme::on_primary;
    } else if (style.danger) {
        face = impl::danger_face(state);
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

    painter_.draw().fill_rounded(
        box, face.scaled_alpha(alpha).scaled_alpha(face_alpha), radius);

    painter_.draw().stroke(box, line.scaled_alpha(alpha), radius,
                           theme::stroke);

    painter_.label_centered(
        box.inset({.left = theme::stroke, .right = theme::stroke}), label,
        style.font_size, text.scaled_alpha(alpha));

    return activated;
}

bool button_widget::checkbox(widget_id id, const rect &box, bool checked,
                             bool enabled, float opacity) {
    widget_state &state = frame_.state(id);

    if (pressable(id, box, state, enabled)) {
        checked = !checked;
    }

    const corners radius = uniform_corners(theme::control_radius);
    const float blend = approach_select(state, checked);

    const color idle_face = impl::neutral_face(state);
    const color on_face = impl::primary_face(state);

    color face = mix(idle_face, on_face, blend);

    const color idle_line =
        mix(theme::border, theme::border_hover, state.hover);

    const color on_line = impl::primary_line(state);

    color line = mix(idle_line, on_line, blend);

    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);

    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    painter_.draw().fill_rounded(box, face.scaled_alpha(alpha), radius);

    painter_.draw().stroke(box, line.scaled_alpha(alpha), radius,
                           theme::stroke);

    if (blend > 0.01F) {
        painter_.label_centered(box, "\xE2\x88\x9A",
                                static_cast<int>(box.h * 0.66F),
                                mix(theme::disabled_text, theme::body_text, on)
                                    .scaled_alpha(alpha * blend));
    }

    return checked;
}

bool button_widget::slider(widget_id id, const rect &box, float &value,
                           const slider_range &range) {
    widget_state &state = frame_.state(id);

    const impl::slider_geometry geometry =
        impl::measure_slider(box, range, value);

    const bool hot = frame_.hot(box);

    const bool changed =
        impl_->drive_slider(id, state, geometry, hot, range, value);

    impl_->paint_slider(state, geometry);

    return changed;
}
} // namespace manotete::engine::ui
