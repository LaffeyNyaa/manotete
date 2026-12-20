#include "manotete/engine/ui/widget_common.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui::widget_detail {
namespace {
/// How far the pointer must travel from where it went down before a press
/// becomes a drag, so a plain click never extends a selection.
constexpr float drag_threshold = 2.0F;
} // namespace

color text_color(const text_steps &steps, const state_shares &shares) {
    const float hovered = std::clamp(shares.hover, 0.0F, 1.0F);
    const float selected = std::clamp(shares.select, 0.0F, 1.0F);
    const float held = std::clamp(shares.press, 0.0F, 1.0F);

    const float level = std::max(hovered, selected * 2.0F);

    const auto step = [steps](float reached) {
        return reached <= 1.0F ? mix(steps.rest, steps.hover, reached)
                               : mix(steps.hover, steps.lit, reached - 1.0F);
    };

    return mix(step(level), step(std::max(level - 1.0F, 0.0F)), held);
}

color face_color(const face_steps &steps, const state_shares &shares) {
    const float hovered = std::clamp(shares.hover, 0.0F, 1.0F);
    const float selected = std::clamp(shares.select, 0.0F, 1.0F);
    const float held = std::clamp(shares.press, 0.0F, 1.0F);

    const color raised =
        mix(mix(steps.rest, steps.hover, hovered), steps.lit, selected);

    return mix(raised, steps.press, held);
}

color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    const face_steps steps{
        .rest = base,
        .hover = hover,
        .lit = base,
        .press = press,
    };

    return face_color(steps, {.hover = hover_amount, .press = press_amount});
}

float approach_select(frame_state &frame, widget_state &state, bool selected,
                      float speed) {
    frame.approach(state.select,
                   {.target = selected ? 1.0F : 0.0F, .speed = speed});

    return state.select;
}

void approach_hover(frame_state &frame, widget_state &state, bool hot) {
    frame.approach(state.hover,
                   {.target = hot ? 1.0F : 0.0F, .speed = hover_speed});
}

void approach_bar(frame_state &frame, widget_state &state, bool hot,
                  bool dragging) {
    frame.approach(state.bar_hover,
                   {.target = hot ? 1.0F : 0.0F, .speed = hover_speed});

    frame.approach(state.bar_drag,
                   {.target = dragging ? 1.0F : 0.0F, .speed = hover_speed});
}

bool scrollbar_hot(const frame_state &frame, const scroll_metrics &metrics,
                   bool enabled) {
    return frame.interactive && !frame.blocked && enabled &&
           scrollbar_hit_rect(metrics, frame.touch.finger_down)
               .contains(frame.mouse);
}

void draw_scrollbar(frame_state &frame, widget_state &state,
                    const scroll_metrics &metrics, const scrollbar_view &view,
                    bool enabled) {
    approach_bar(frame, state, scrollbar_hot(frame, metrics, enabled),
                 state.dragging);

    paint_scrollbar(*frame.draw, metrics,
                    {
                        .offset = view.offset,
                        .alpha = view.alpha,
                        .hover = state.bar_hover,
                        .drag = state.bar_drag,
                    });
}

void draw_text(frame_state &frame, const rect &box, std::string_view text,
               const text_style &style) {
    frame.text->draw(*frame.draw, text, box, style);
}

void label_centered(frame_state &frame, const rect &box, std::string_view text,
                    int size, const color &tint) {
    text_style style = make_text_style(size, tint, text_align::Center);
    style.line_height = box.h;
    draw_text(frame, box, text, style);
}

rect text_content_box(const rect &box) {
    return box.inset({
        .left = text_box_padding_x,
        .top = text_box_padding_y,
        .right = text_box_padding_x,
        .bottom = text_box_padding_y,
    });
}

void clamp_text_offsets(std::string_view text, widget_state &state) {
    state.caret = std::min(state.caret, text.size());
    state.anchor = std::min(state.anchor, text.size());
}

void drop_idle_selection(widget_state &state, bool focused) {
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }
}

text_selection selection_span(std::size_t caret, std::size_t anchor) {
    return {.begin = std::min(caret, anchor), .end = std::max(caret, anchor)};
}

bool erase_selected_text(std::string &text, std::size_t &caret,
                         std::size_t &anchor) {
    if (caret == anchor) {
        return false;
    }

    const text_selection span = selection_span(caret, anchor);

    text.erase(span.begin, span.end - span.begin);
    caret = span.begin;
    anchor = span.begin;

    return true;
}

bool copy_selection(std::string_view text, std::size_t caret,
                    std::size_t anchor) {
    if (caret == anchor) {
        return false;
    }

    const text_selection span = selection_span(caret, anchor);
    const std::string copied(text.substr(span.begin, span.end - span.begin));

    SDL_SetClipboardText(copied.c_str());

    return true;
}

bool erase_previous_codepoint(std::string &text, widget_state &state) {
    if (state.caret == 0) {
        return false;
    }

    const std::size_t begin = core::utf8_previous(text, state.caret);

    text.erase(begin, state.caret - begin);
    state.caret = begin;
    state.anchor = begin;

    return true;
}

bool erase_next_codepoint(std::string &text, std::size_t &caret) {
    if (caret >= text.size()) {
        return false;
    }

    const std::size_t end = core::utf8_next(text, caret);

    text.erase(caret, end - caret);

    return true;
}

std::optional<std::string> clipboard_text() {
    const auto release = [](char *value) { SDL_free(value); };

    const std::unique_ptr<char, decltype(release)> clipboard(
        SDL_GetClipboardText(), release);

    if (clipboard == nullptr) {
        return std::nullopt;
    }

    return std::string(clipboard.get());
}

std::string strip_carriage_returns(std::string_view text) {
    std::string stripped;
    stripped.reserve(text.size());

    std::ranges::copy_if(text, std::back_inserter(stripped),
                         [](char value) { return value != '\r'; });

    return stripped;
}

void select_all(std::string_view text, widget_state &state) {
    state.anchor = 0;
    state.caret = text.size();
}

bool erase_backward(std::string &text, widget_state &state) {
    if (erase_selected_text(text, state.caret, state.anchor)) {
        return true;
    }

    return erase_previous_codepoint(text, state);
}

bool erase_forward(std::string &text, widget_state &state) {
    if (erase_selected_text(text, state.caret, state.anchor)) {
        return true;
    }

    return erase_next_codepoint(text, state.caret);
}

edit_command edit_command_of(const key_event &key) {
    if ((key.modifiers & SDL_KMOD_CTRL) == 0) {
        return edit_command::None;
    }

    switch (key.keycode) {
    case SDLK_A:
        return edit_command::SelectAll;
    case SDLK_C:
        return edit_command::Copy;
    case SDLK_X:
        return edit_command::Cut;
    case SDLK_V:
        return edit_command::Paste;
    case SDLK_Z:
        return edit_command::Undo;
    case SDLK_Y:
        return edit_command::Redo;
    default:
        return edit_command::None;
    }
}

bool pointer_held(const frame_state &frame) {
    return frame.mouse_down || frame.touch.finger_down;
}

bool finger_taken(const frame_state &frame, widget_id id) {
    return frame.touch_capture != 0 && frame.touch_capture != id;
}

void begin_pointer_edit(frame_state &frame, widget_id id, widget_state &state) {
    state.press_position = frame.mouse;
    state.dragging = false;
    frame.pressed_id = id;
    frame.focus_id = id;
    frame.focus_clicked = true;
}

void update_drag_latch(frame_state &frame, widget_id id, widget_state &state,
                       bool active) {
    if (!active || frame.pressed_id != id || !frame.mouse_down ||
        state.dragging) {
        return;
    }

    if (std::abs(frame.mouse.x - state.press_position.x) > drag_threshold ||
        std::abs(frame.mouse.y - state.press_position.y) > drag_threshold) {
        state.dragging = true;
    }
}

void release_pointer_edit(frame_state &frame, widget_id id,
                          widget_state &state) {
    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        state.dragging = false;
    }
}

caret_paint caret_paint_of(frame_state &frame, widget_state &state,
                           bool focused, bool clicked, bool typed) {
    const bool selecting = focused && state.caret != state.anchor;

    const float blink = caret_opacity(
        frame, state, focused || clicked, selecting,
        clicked || typed || !frame.composition.empty() || caret_restart(frame));

    return {.selecting = selecting, .blink = blink};
}

void text_field_frame(frame_state &frame, const rect &box, widget_state &state,
                      bool focused, bool enabled, float alpha) {
    frame.approach(state.focus,
                   {.target = focused ? 1.0F : 0.0F, .speed = hover_speed});

    // The field owns its own enable glide because no pressable() drives these
    // states: a disabled field must fade to its disabled border the way a
    // disabled button does, not snap to it the frame the flag flips.
    if (!state.enabled_known) {
        state.enabled = enabled ? 1.0F : 0.0F;
        state.enabled_known = true;
    }

    frame.approach(state.enabled,
                   {.target = enabled ? 1.0F : 0.0F, .speed = enable_speed});

    frame.draw->fill_rounded(
        box,
        mix(theme::input, theme::input_focus, state.focus).scaled_alpha(alpha),
        uniform_corners(theme::input_radius));

    const color stroke_color =
        mix(theme::border, theme::border_focus, state.focus);

    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    frame.draw->stroke(
        box, mix(theme::border_disabled, stroke_color, on).scaled_alpha(alpha),
        uniform_corners(theme::input_radius), theme::stroke);
}

void publish_text_focus(frame_state &frame, widget_id id, const rect &box,
                        const rect &caret_box) {
    frame.text_focus_id = id;
    frame.text_focus_box = box;
    frame.text_focus_cursor = caret_box.x - box.x;
    frame.text_focus_caret = caret_box;
}

void draw_caret(frame_state &frame, const rect &caret_box, float blink,
                float alpha) {
    if (blink <= 0.0F) {
        return;
    }

    const auto level =
        static_cast<std::uint8_t>(std::lround(blink * 255.0F * alpha));

    frame.draw->fill(caret_box, theme::body_text.with_alpha(level));
}
} // namespace manotete::engine::ui::widget_detail
