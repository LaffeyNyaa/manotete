#include <algorithm>
#include <cmath>
#include <cstdint>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/context_state.h"

namespace manotete::engine::ui {
namespace {
point touch_in_dp(const context_state &state, point normalized) {
    normalized.x *= static_cast<float>(state.pixel_width);
    normalized.y *= static_cast<float>(state.pixel_height);

    normalized.x =
        (normalized.x - static_cast<float>(state.inset.left)) / state.scale;

    normalized.y =
        (normalized.y - static_cast<float>(state.inset.top)) / state.scale;

    return normalized;
}

point mouse_in_dp(const context_state &state) {
    point result = state.pending_mouse;

    result.x = (result.x - static_cast<float>(state.inset.left)) / state.scale;
    result.y = (result.y - static_cast<float>(state.inset.top)) / state.scale;
    return result;
}
} // namespace

void record_context_mouse(context_state &state, const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        state.pending_mouse = {.x = event.motion.x, .y = event.motion.y};
        state.pending_mouse_valid = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        state.pending_mouse = {.x = event.button.x, .y = event.button.y};
        state.pending_mouse_valid = true;

        if (event.button.button == SDL_BUTTON_LEFT) {
            state.pending_left_down = true;
            state.left_down = true;
        } else if (event.button.button == SDL_BUTTON_RIGHT) {
            state.pending_right_down = true;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            state.pending_middle_down = true;
            state.middle_down = true;
        }

        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        // A release carries the position it happened at, which can be newer
        // than the last motion event when the pointer is warped or synthesized.
        state.pending_mouse = {.x = event.button.x, .y = event.button.y};
        state.pending_mouse_valid = true;

        if (event.button.button == SDL_BUTTON_LEFT) {
            state.pending_left_up = true;
            state.left_down = false;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            state.middle_down = false;
        }

        break;
    case SDL_EVENT_MOUSE_WHEEL:
        state.pending_wheel += event.wheel.y;
        break;
    default:
        break;
    }
}

void record_context_text(context_state &state, const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN: {
        const auto modifiers = static_cast<std::uint16_t>(event.key.mod);

        state.pending_keys.push_back({
            .keycode = event.key.key,
            .modifiers = modifiers,
            .repeat = event.key.repeat,
        });

        break;
    }
    case SDL_EVENT_KEY_UP:
        break;
    case SDL_EVENT_TEXT_INPUT:
        state.pending_text += event.text.text;
        break;
    case SDL_EVENT_TEXT_EDITING:
        state.pending_composition = event.edit.text;
        break;
    default:
        break;
    }
}

void record_context_touch(context_state &state, const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN: {
        const point position =
            touch_in_dp(state, {.x = event.tfinger.x, .y = event.tfinger.y});

        const bool first = state.touch.count == 0;

        touch_detail::down(
            state.touch, event.tfinger.fingerID, position,
            static_cast<std::uint64_t>(event.tfinger.timestamp / 1000000U));

        state.pending_mouse = {
            .x = event.tfinger.x * static_cast<float>(state.pixel_width),
            .y = event.tfinger.y * static_cast<float>(state.pixel_height),
        };

        state.pending_mouse_valid = true;

        if (first) {
            state.pending_left_down = true;
            state.pending_left_up = false;
            state.left_down = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_MOTION: {
        const point position =
            touch_in_dp(state, {.x = event.tfinger.x, .y = event.tfinger.y});

        touch_detail::move(state.touch, event.tfinger.fingerID, position);

        if (state.touch.count > 0 &&
            state.touch.fingers.at(0).id == event.tfinger.fingerID) {
            state.pending_mouse = {
                .x = event.tfinger.x * static_cast<float>(state.pixel_width),
                .y = event.tfinger.y * static_cast<float>(state.pixel_height),
            };

            state.pending_mouse_valid = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_UP:
        touch_detail::up(state.touch, event.tfinger.fingerID);
        state.pending_left_up = state.touch.tap_pending;
        state.left_down = false;
        break;
    case SDL_EVENT_FINGER_CANCELED:
        touch_detail::cancel(state.touch);
        state.pending_left_up = false;
        state.left_down = false;
        break;
    default:
        break;
    }
}

void assemble_context_frame(context_state &state, touch_gesture &gestures) {
    frame_state &frame = state.frame;

    frame.gpu = state.gpu;
    frame.draw = &state.draw;
    frame.text = &state.text;
    frame.scale = state.scale;
    frame.dp_width = state.dp_width;
    frame.dp_height = state.dp_height;
    frame.pixel_width = state.pixel_width;
    frame.pixel_height = state.pixel_height;

    // The viewport is the window rather than the safe area, so a screen that
    // fills it still paints behind the protected edges while its own layout
    // origin stays inside them; the recorder shifts every vertex by the same
    // top-left.
    frame.viewport = {
        .x = -static_cast<float>(state.inset.left) / state.scale,
        .y = -static_cast<float>(state.inset.top) / state.scale,
        .w = static_cast<float>(state.full_dp_width),
        .h = static_cast<float>(state.full_dp_height),
    };

    frame.dt = state.delta_time;

    if (state.pending_mouse_valid) {
        state.mouse_dp = mouse_in_dp(state);
        state.pending_mouse_valid = false;
    }

    frame.mouse = state.mouse_dp;
    frame.mouse.y += state.pan;

    frame.mouse_down =
        state.left_down && !gestures.suppress_click && !gestures.long_pressed;

    frame.mouse_pressed = state.pending_left_down && !gestures.suppress_click;
    frame.mouse_released = state.pending_left_up && !gestures.suppress_click;
    frame.right_pressed = state.pending_right_down || gestures.long_pressed;
    frame.middle_pressed = state.pending_middle_down;
    frame.middle_down = state.middle_down;
    frame.wheel = state.pending_wheel;
    frame.wheel_used = false;
    frame.touch = gestures;
    state.touch.tap_pending = false;

    // Swapping keeps the buffer the previous frame filled, so a frame that
    // types or presses keys does not allocate a fresh one.
    frame.keys.swap(state.pending_keys);
    frame.text_input.swap(state.pending_text);
    frame.composition.swap(state.pending_composition);

    state.pending_keys.clear();
    state.pending_text.clear();
    state.pending_composition.clear();

    frame.interactive = true;
    frame.blocked = state.cover > 0.01F;
    frame.popups.clear();
    frame.scroll_depth = 0;
    frame.focus_clicked = false;
    frame.text_focus_id = 0;
    frame.text_focus_box = {};
    frame.text_focus_cursor = 0.0F;
    frame.text_focus_caret = {};

    // A claim only lives as long as the finger that made it, so a screen that
    // stopped drawing its draggable control cannot keep the page from
    // scrolling.
    if (state.touch.count == 0) {
        state.touch_capture = 0;
    }

    frame.touch_capture = state.touch_capture;

    if (gestures.suppress_click || gestures.long_pressed) {
        frame.pressed_id = 0;
    }

    state.pending_left_down = false;
    state.pending_left_up = false;
    state.pending_right_down = false;
    state.pending_middle_down = false;
    state.pending_wheel = 0.0F;
}

void sync_context_text_input(context_state &state) {
    SDL_Window *window = state.gpu->window();

    if (window == nullptr) {
        return;
    }

    if (state.frame.text_focus_id == 0) {
        if (state.text_active) {
            SDL_StopTextInput(window);
            state.text_active = false;
            state.text_area = {};
            state.text_cursor = -1;
        }

        return;
    }

    if (!state.text_active) {
        state.text_active =
            SDL_StartTextInput(window) && SDL_TextInputActive(window);
    }

    if (!state.text_active) {
        return;
    }

    const frame_state &frame = state.frame;

    const int box_width =
        static_cast<int>(std::lround(frame.text_focus_box.w * state.scale));

    const int box_height =
        static_cast<int>(std::lround(frame.text_focus_box.h * state.scale));

    // The protected edges shift the layout origin, so the rectangle the input
    // method anchors its candidates on is measured from the window's corner.
    const int area_left =
        static_cast<int>(std::lround(frame.text_focus_box.x * state.scale)) +
        state.inset.left;

    const int area_top =
        static_cast<int>(
            std::lround((frame.text_focus_box.y - state.pan) * state.scale)) +
        state.inset.top;

    // The pan can move the focused box above the window while the keyboard is
    // still animating in, so keep the rectangle the input method gets inside
    // the window.
    const SDL_Rect area{
        .x = std::clamp(area_left, 0,
                        std::max(0, state.pixel_width - box_width)),
        .y = std::clamp(area_top, 0,
                        std::max(0, state.pixel_height - box_height)),
        .w = box_width,
        .h = box_height,
    };

    const int cursor =
        static_cast<int>(std::lround(frame.text_focus_cursor * state.scale));

    if (area.x == state.text_area.x && area.y == state.text_area.y &&
        area.w == state.text_area.w && area.h == state.text_area.h &&
        cursor == state.text_cursor) {
        return;
    }

    SDL_SetTextInputArea(window, &area, cursor);
    state.text_area = area;
    state.text_cursor = cursor;
}
} // namespace manotete::engine::ui
