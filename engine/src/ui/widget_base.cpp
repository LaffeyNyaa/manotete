#include "manotete/engine/ui/widget_base.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/text_edit_buffer.h"

namespace manotete::engine::ui {
namespace {
/// How far the pointer must travel from where it went down before a press
/// becomes a drag, so a plain click never extends a selection.
constexpr float drag_threshold = 2.0F;
} // namespace

widget_base::~widget_base() = default;

widget_base::widget_base(frame &target, surface_painter &painter)
    : frame_(target), painter_(painter) {}

void widget_base::approach_hover(widget_state &state, bool hot) const {
    frame_.approach(state.hover, {
                                     .target = hot ? 1.0F : 0.0F,
                                     .speed = widget_detail::hover_speed,
                                 });
}

float widget_base::approach_select(widget_state &state, bool selected,
                                   float speed) const {
    frame_.approach(state.select,
                    {.target = selected ? 1.0F : 0.0F, .speed = speed});

    return state.select;
}

void widget_base::approach_bar(widget_state &state, bool hot,
                               bool dragging) const {
    frame_.approach(state.bar_hover, {
                                         .target = hot ? 1.0F : 0.0F,
                                         .speed = widget_detail::hover_speed,
                                     });

    frame_.approach(state.bar_drag, {
                                        .target = dragging ? 1.0F : 0.0F,
                                        .speed = widget_detail::hover_speed,
                                    });
}

bool widget_base::pressable(widget_id id, const rect &box, widget_state &state,
                            bool enabled) {
    if (!state.enabled_known) {
        state.enabled = enabled ? 1.0F : 0.0F;
        state.enabled_known = true;
    }

    frame_.approach(state.enabled, {
                                       .target = enabled ? 1.0F : 0.0F,
                                       .speed = widget_detail::enable_speed,
                                   });

    const bool hot = frame_.hot(box) && enabled;

    approach_hover(state, hot);

    const auto &pointer = frame_.pointer();
    const auto buttons = pointer.buttons();
    const widget_id pressed_id = frame_.focus().pressed_id();

    if (hot && buttons.pressed && pressed_id == 0) {
        frame_.focus().set_pressed_id(id);
    }

    const bool held = buttons.down && frame_.focus().pressed_id() == id;

    frame_.approach(state.press, {
                                     .target = held && enabled ? 1.0F : 0.0F,
                                     .speed = widget_detail::press_speed,
                                 });

    if (buttons.released && frame_.focus().pressed_id() == id) {
        // Only the control under the release may finish the click: a control in
        // a layer below can share the id, and stealing the release there would
        // leave the popup button dead while the hidden one pulses instead.
        if (!box.contains(pointer.mouse())) {
            return false;
        }

        frame_.focus().set_pressed_id(0);

        return hot;
    }

    return false;
}

void widget_base::begin_pointer_edit(widget_id id, widget_state &state) {
    state.press_position = frame_.pointer().mouse();
    state.dragging = false;
    frame_.focus().set_pressed_id(id);
    frame_.focus().set_focus_id(id);
    frame_.focus().set_focus_clicked(true);
}

void widget_base::release_pointer_edit(widget_id id, widget_state &state) {
    if (frame_.pointer().buttons().released &&
        frame_.focus().pressed_id() == id) {
        frame_.focus().set_pressed_id(0);
        state.dragging = false;
    }
}

void widget_base::update_drag_latch(widget_id id, widget_state &state,
                                    bool active) {
    const point mouse = frame_.pointer().mouse();

    if (!active || frame_.focus().pressed_id() != id ||
        !frame_.pointer().buttons().down || state.dragging) {
        return;
    }

    if (std::abs(mouse.x - state.press_position.x) > drag_threshold ||
        std::abs(mouse.y - state.press_position.y) > drag_threshold) {
        state.dragging = true;
    }
}

float widget_base::caret_opacity(widget_state &state, bool focused,
                                 bool selecting, bool restart) {
    return frame_.buffer().caret_opacity(state, focused, selecting, restart);
}

widget_detail::caret_paint widget_base::caret_paint_of(widget_state &state,
                                                       bool focused,
                                                       bool clicked,
                                                       bool typed) {
    const bool selecting = focused && state.caret != state.anchor;

    const float blink = caret_opacity(
        state, focused || clicked, selecting,
        clicked || typed || !frame_.keys().composition().empty() ||
            caret_restart());

    return {.selecting = selecting, .blink = blink};
}

bool widget_base::pointer_held() const {
    const auto buttons = frame_.pointer().buttons();
    return buttons.down || frame_.pointer().touch().finger_down;
}

bool widget_base::finger_taken(widget_id id) const {
    const widget_id capture = frame_.focus().touch_capture();
    return capture != 0 && capture != id;
}

bool widget_base::caret_restart() const {
    return frame_.buffer().caret_restart();
}
} // namespace manotete::engine::ui
