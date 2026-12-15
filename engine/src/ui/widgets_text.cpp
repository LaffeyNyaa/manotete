#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

using core::utf8_byte_at;
using core::utf8_codepoints_before;
using core::utf8_next;
using core::utf8_previous;

namespace {
/** Rebuilds the bullet run a password field paints; the field caches it because
    the run only changes with the code point count of the real text, which a
    frame that merely moves the caret must not pay for. */
void refresh_password_mask(widget_state &state, const std::string &text) {
    const std::size_t codepoints = utf8_codepoints_before(text, text.size());

    if (state.mask_codepoints == codepoints) {
        return;
    }

    state.mask.clear();
    state.mask.reserve(codepoints * 3U);

    for (std::size_t index = 0; index < codepoints; ++index) {
        state.mask += "\xE2\x80\xA2";
    }

    state.mask_codepoints = codepoints;
}

/** The layout offset one byte of the real text occupies in the run the field
    paints: a password field lays out a three-byte bullet per code point, so the
    two offsets differ even though they name the same caret. */
std::size_t shown_offset(bool password, const std::string &text,
                         std::size_t byte) {
    if (!password) {
        return byte;
    }

    return utf8_codepoints_before(text, byte) * 3U;
}

/** The byte of the real text under one layout offset of the painted run. */
std::size_t text_offset(bool password, const std::string &text,
                        std::size_t shown_byte) {
    if (!password) {
        return shown_byte;
    }

    return utf8_byte_at(text, shown_byte / 3U);
}

/** The caret byte the pointer landed on, resolved from the painted run back to
    the real text. */
std::size_t pointer_caret(frame_state &frame, const widget_state &state,
                          const rect &content, std::string_view shown,
                          const text_style &style, bool password,
                          const std::string &text) {
    const std::size_t shown_byte = frame.text->caret_index(
        shown, style, frame.mouse.x - content.x + state.scroll);

    return text_offset(password, text, shown_byte);
}

/** Backspace: the selection first, then one code point before the caret. */
void erase_backward(std::string &text, widget_state &state, bool &changed) {
    if (erase_selected_text(text, state.caret, state.anchor)) {
        changed = true;
        return;
    }

    if (state.caret == 0) {
        return;
    }

    const std::size_t begin = utf8_previous(text, state.caret);

    text.erase(begin, state.caret - begin);
    state.caret = begin;
    state.anchor = begin;
    changed = true;
}

/** Delete: the selection first, then one code point after the caret. */
void erase_forward(std::string &text, widget_state &state, bool &changed) {
    if (erase_selected_text(text, state.caret, state.anchor)) {
        changed = true;
        return;
    }

    if (state.caret >= text.size()) {
        return;
    }

    const std::size_t end = utf8_next(text, state.caret);

    text.erase(state.caret, end - state.caret);
    changed = true;
}

/** Moves the caret for one cursor key, dropping the anchor unless Shift extends
    the selection. */
void move_caret(std::uint32_t keycode, bool extend, std::string &text,
                widget_state &state) {
    if (keycode == SDLK_LEFT) {
        state.caret = utf8_previous(text, state.caret);
    } else if (keycode == SDLK_RIGHT) {
        state.caret = utf8_next(text, state.caret);
    } else if (keycode == SDLK_HOME) {
        state.caret = 0;
    } else {
        state.caret = text.size();
    }

    if (!extend) {
        state.anchor = state.caret;
    }
}

/** The Ctrl shortcuts of a field: select all, copy, cut and paste. A copy still
    runs on a plain C because the platform clipboard must keep the selection
    even when only the cut erases it. */
void clipboard_key(const key_event &key, std::string &text, widget_state &state,
                   std::size_t max_length, text_charset charset,
                   bool &changed) {
    if ((key.modifiers & SDL_KMOD_CTRL) == 0) {
        return;
    }

    switch (key.keycode) {
    case SDLK_A:
        select_all(text, state);
        return;

    case SDLK_V: {
        const std::optional<std::string> pasted = clipboard_text();

        if (pasted && text_insert(text, state.caret, state.anchor, *pasted,
                                  max_length, charset)) {
            changed = true;
        }

        return;
    }
    default:
        break;
    }

    if (!copy_selection(text, state.caret, state.anchor)) {
        return;
    }

    if (key.keycode == SDLK_X) {
        erase_selected_text(text, state.caret, state.anchor);
        changed = true;
    }
}

/** One key press applied to the focused field. */
void apply_field_key(const key_event &key, std::string &text,
                     widget_state &state, std::size_t max_length,
                     text_charset charset, text_input_result &result) {
    const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;

    switch (key.keycode) {
    case SDLK_BACKSPACE:
        erase_backward(text, state, result.changed);
        break;
    case SDLK_DELETE:
        erase_forward(text, state, result.changed);
        break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
    case SDLK_HOME:
    case SDLK_END:
        move_caret(key.keycode, extend, text, state);
        break;
    case SDLK_A:
    case SDLK_C:
    case SDLK_X:
    case SDLK_V:
        clipboard_key(key, text, state, max_length, charset, result.changed);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        result.submitted = true;
        break;
    default:
        break;
    }
}

/** Applies this frame's keys and typed text to the focused field; the input
    method owns the keys while it is composing, so the keys wait then. */
void edit_focused_field(frame_state &frame, bool focused, std::string &text,
                        widget_state &state, std::size_t max_length,
                        text_charset charset, text_input_result &result) {
    if (!focused) {
        return;
    }

    result.focused = true;

    if (frame.composition.empty()) {
        for (const key_event &key : frame.keys) {
            apply_field_key(key, text, state, max_length, charset, result);
        }
    }

    if (frame.text_input.empty()) {
        return;
    }

    if (text_insert(text, state.caret, state.anchor, frame.text_input,
                    max_length, charset)) {
        result.changed = true;
    }

    frame.text_input.clear();
}

/** Scrolls the field so the caret stays inside its content box. */
void follow_caret(widget_state &state, float caret_x, float width) {
    if (caret_x - state.scroll > width) {
        state.scroll = caret_x - width;
    }

    if (caret_x - state.scroll < 0.0F) {
        state.scroll = caret_x;
    }

    state.scroll = std::max(state.scroll, 0.0F);
}

/** Paints the selection highlight behind the text; the caller clipped the draw
    list to the content box already. */
void paint_selection(frame_state &frame, const widget_state &state,
                     const rect &content, std::string_view shown,
                     const text_style &style, bool password,
                     const std::string &text, float alpha) {
    const text_selection span = selection_span(state.caret, state.anchor);

    const float from = frame.text->caret_offset(
        shown, style, shown_offset(password, text, span.begin));

    const float to = frame.text->caret_offset(
        shown, style, shown_offset(password, text, span.end));

    frame.draw->fill(
        {
            .x = content.x + from - state.scroll,
            .y = content.y - 2.0F,
            .w = to - from,
            .h = content.h + 4.0F,
        },
        theme::selection.scaled_alpha(alpha));
}

/** The pointer half of a field: it takes the focus on a press, extends the
    selection while the pointer drags and releases the edit when it lifts;
    reports whether this frame's press landed inside the field. */
bool begin_pointer(frame_state &frame, widget_id id, widget_state &state,
                   const rect &content, std::string_view shown,
                   const text_style &style, bool password,
                   const std::string &text, bool hot) {
    bool clicked = false;

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        begin_pointer_edit(frame, id, state);
        clicked = true;

        const std::size_t landed =
            pointer_caret(frame, state, content, shown, style, password, text);

        state.caret = landed;
        state.anchor = landed;
    }

    // The latch waits for the pointer to move away from where it went down;
    // measuring against the content origin latched every press inside the box,
    // so a plain click became a selection drag. Both axes count, like the
    // multi-line area.
    update_drag_latch(frame, id, state, true);

    if (state.dragging && frame.mouse_down) {
        const std::size_t dragged =
            pointer_caret(frame, state, content, shown, style, password, text);

        state.caret = dragged;
    }

    release_pointer_edit(frame, id, state);

    return clicked;
}

/** Paints the field under the text: its face, the selection, the run it shows,
    the composition it is composing unless the password hides it, and the caret
    at `caret`. */
void draw_field(frame_state &frame, widget_id id, const rect &box,
                widget_state &state, const rect &content,
                std::string_view shown, const text_style &style, bool password,
                const std::string &text, float caret, const caret_paint &paint,
                bool focused, float alpha) {
    text_field_frame(frame, box, state, focused, true, alpha);

    frame.draw->push_clip(content);

    if (paint.selecting) {
        paint_selection(frame, state, content, shown, style, password, text,
                        alpha);
    }

    text_style visible = style;
    visible.tint = theme::body_text.scaled_alpha(alpha);

    frame.text->draw(*frame.draw, shown,
                     {
                         .x = content.x - state.scroll,
                         .y = content.y,
                         .w = content.w + state.scroll,
                         .h = content.h,
                     },
                     visible);

    // A password must not reveal the input method's provisional text.
    if (!frame.composition.empty() && !password) {
        frame.text->draw(*frame.draw, frame.composition,
                         {
                             .x = content.x + caret,
                             .y = content.y,
                             .w = content.w,
                             .h = content.h,
                         },
                         visible);
    }

    const rect caret_box{
        .x = content.x + caret,
        .y = content.y,
        .w = 1.0F,
        .h = content.h,
    };

    if (focused) {
        publish_text_focus(frame, id, box, caret_box);
    }

    draw_caret(frame, caret_box, paint.blink, alpha);

    frame.draw->pop_clip();
}
} // namespace

bool text_insert(std::string &text, std::size_t &caret, std::size_t &anchor,
                 std::string_view inserted, std::size_t max_length,
                 text_charset charset) {
    std::string filtered;
    std::string_view accepted = inserted;

    if (charset == text_charset::Digits) {
        std::ranges::copy_if(
            inserted, std::back_inserter(filtered),
            [](char value) { return value >= '0' && value <= '9'; });

        accepted = filtered;
    }

    if (accepted.empty()) {
        return false;
    }

    const std::size_t begin = std::min({caret, anchor, text.size()});
    const std::size_t end = std::min(std::max(caret, anchor), text.size());
    const std::size_t remaining = text.size() - (end - begin);

    if (max_length != 0 && remaining + accepted.size() > max_length) {
        return false;
    }

    text.replace(begin, end - begin, accepted);
    caret = begin + accepted.size();
    anchor = caret;

    return true;
}

text_input_result text_input(frame_state &frame, widget_id id, const rect &box,
                             std::string &text, std::size_t max_length,
                             bool password, float opacity,
                             text_charset charset) {
    widget_state &state = frame.state(id);
    text_input_result result;

    // The screen can replace the text while the field is focused, so the
    // offsets have to be clamped before an erase relies on them.
    clamp_text_offsets(text, state);

    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    const text_style style =
        make_text_style(theme::body_size, theme::body_text, text_align::Left);

    const bool hot = frame.hot(box);

    const bool focused =
        frame.focus_id == id && frame.interactive && !frame.blocked;

    // A field that lost the focus must drop its selection, or the highlight
    // would outlive the editing session and paint over an idle field.
    drop_idle_selection(state, focused);

    const rect content = text_content_box(box);

    if (password) {
        refresh_password_mask(state, text);
    }

    const std::string_view shown =
        password ? std::string_view(state.mask) : std::string_view(text);

    const bool clicked = begin_pointer(frame, id, state, content, shown, style,
                                       password, text, hot);

    // The typed flag has to be read before the input is consumed, or the caret
    // restart below would miss the frame the character arrives on.
    const bool typed = !frame.text_input.empty();

    edit_focused_field(frame, focused, text, state, max_length, charset,
                       result);

    const caret_paint paint =
        caret_paint_of(frame, state, focused, clicked, typed);

    const float caret_x = frame.text->caret_offset(
        shown, style, shown_offset(password, text, state.caret));

    follow_caret(state, caret_x, content.w);

    draw_field(frame, id, box, state, content, shown, style, password, text,
               caret_x - state.scroll, paint, focused, alpha);

    return result;
}
} // namespace manotete::engine::ui
