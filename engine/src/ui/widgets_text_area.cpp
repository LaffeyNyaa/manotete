#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {

using namespace widget_detail;

namespace {

using core::utf8_codepoint;
using core::utf8_decode;
using core::utf8_next;
using core::utf8_previous;

using text_detail::caret_spot;
using text_detail::caret_spot_of;
using text_detail::offset_at_pointer;
using text_detail::text_layout;
using text_detail::text_offset_at;
using text_detail::text_row_at;
using text_detail::text_row_position;
using text_detail::word_at;

/** How many edits the area can undo before the oldest snapshot is dropped. */
constexpr std::size_t undo_limit = 50;

/** Seconds within which a second press counts as a double click. */
constexpr float double_click_window = 0.35f;

} // namespace

text_input_result text_area(frame_state &frame, widget_id id, const rect &box,
                            std::string &text, std::size_t max_length,
                            bool enabled, float opacity) {
    widget_state &state = frame.state(id);
    text_input_result result;

    state.click_timer = std::max(0.0f, state.click_timer - frame.dt);

    // The screen can replace the text while the area is focused, so the
    // offsets have to be clamped before an erase relies on them.
    if (state.caret > text.size()) {
        state.caret = text.size();
    }

    if (state.anchor > text.size()) {
        state.anchor = text.size();
    }

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const float padding = text_box_padding_x;
    const float vertical = text_box_padding_y;

    constexpr float scroll_rate = 22.0f;
    constexpr float scroll_snap = 0.05f;

    text_style style =
        make_text_style(theme::body_size, theme::body_text, text_align::Left);

    style.wrap = true;

    const bool hot = frame.hot(box);
    bool clicked = false;
    bool moved = false;

    const bool focused =
        enabled && frame.focus_id == id && frame.interactive && !frame.blocked;

    // A disabled area may not keep the focus it had, or the input method would
    // stay parked on a field that ignores every key.
    if (!enabled) {
        if (frame.focus_id == id) {
            frame.focus_id = 0;
        }

        state.anchor = state.caret;
        state.dragging = false;
        state.click_timer = 0.0f;
    }

    // A field that lost the focus must drop its selection, or the highlight
    // would outlive the editing session and paint over an idle field.
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }

    const rect content = box.inset(padding, vertical, padding, vertical);

    const float line = frame.text->line_height(style);
    const float row_step = line + style.line_gap;

    const auto layout_now = [&]() -> std::shared_ptr<const text_layout> {
        return frame.text->layout(text, style, content.w);
    };

    const bool typed = !frame.text_input.empty();

    if (enabled && hot && frame.mouse_pressed && frame.pressed_id == 0) {
        const bool double_click = state.click_timer > 0.0f;

        state.click_timer = double_click_window;
        state.press_position = frame.mouse;
        frame.pressed_id = id;
        frame.focus_id = id;
        frame.focus_clicked = true;
        clicked = true;
        state.dragging = false;

        if (double_click) {
            const text_row_position position =
                pointer_position(*frame.text, *layout_now(), style, content,
                                 state.scroll_shown, row_step, frame.mouse);

            const auto [begin, end] = word_at(*layout_now(), text, position);

            state.anchor = begin;
            state.caret = end;
        } else {
            state.caret = offset_at_pointer(*frame.text, *layout_now(), text,
                                            style, content, state.scroll_shown,
                                            row_step, frame.mouse);

            state.anchor = state.caret;
        }

        moved = true;
    }

    // The drag latch waits for the pointer to move from where it went down;
    // comparing against the content origin would latch every press that is not
    // exactly at the box corner. Both axes count, or a purely vertical drag
    // across a wrapped row would not extend the selection.
    if (enabled && frame.pressed_id == id && frame.mouse_down &&
        !state.dragging &&
        (std::abs(frame.mouse.x - state.press_position.x) > 2.0f ||
         std::abs(frame.mouse.y - state.press_position.y) > 2.0f)) {
        state.dragging = true;
    }

    if (enabled && state.dragging && frame.mouse_down &&
        frame.pressed_id == id) {
        state.caret =
            offset_at_pointer(*frame.text, *layout_now(), text, style, content,
                              state.scroll_shown, row_step, frame.mouse);

        moved = true;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        state.dragging = false;
    }

    bool recorded = false;

    const auto record = [&] {
        if (recorded) {
            return;
        }

        recorded = true;

        // A swapped text belongs to another field, so replaying this field's
        // history into it would corrupt both.
        if (state.history_text_valid && state.history_text != text) {
            state.undo.clear();
            state.redo.clear();
        }

        if (state.undo.size() >= undo_limit) {
            state.undo.erase(state.undo.begin());
        }

        state.undo.push_back({text, state.caret, state.anchor});
        state.redo.clear();
    };

    // The insert runs on a copy so a refused edit records no undo step.
    const auto insert = [&](std::string_view incoming) {
        std::string edited = text;
        std::size_t caret = state.caret;
        std::size_t anchor = state.anchor;

        if (!text_insert(edited, caret, anchor, incoming, max_length,
                         text_charset::Any)) {
            return false;
        }

        record();

        text = std::move(edited);
        state.caret = caret;
        state.anchor = anchor;

        return true;
    };

    // Cutting, Backspace and Delete all replace the selection the same way, so
    // the undo snapshot, the caret fold and the change report live once.
    const auto erase_selection = [&] {
        if (state.caret == state.anchor) {
            return false;
        }

        const std::size_t begin = std::min(state.caret, state.anchor);
        const std::size_t end = std::max(state.caret, state.anchor);

        record();
        text.erase(begin, end - begin);
        state.caret = begin;
        state.anchor = begin;
        result.changed = true;
        moved = true;

        return true;
    };

    // Undo and redo are mirrors of each other: one stack feeds the other and
    // the restored snapshot carries its own selection.
    const auto replay = [&](std::vector<text_edit_snapshot> &from,
                            std::vector<text_edit_snapshot> &to) {
        to.push_back({text, state.caret, state.anchor});

        if (to.size() > undo_limit) {
            to.erase(to.begin());
        }

        text_edit_snapshot snapshot = std::move(from.back());
        from.pop_back();
        text = std::move(snapshot.text);
        state.caret = snapshot.caret;
        state.anchor = snapshot.anchor;
        result.changed = true;
        moved = true;
    };

    // A screen may swap the buffer while the area sits idle; validating the
    // snapshot only when undo or redo is used keeps an idle frame from
    // scanning and copying a large text just to notice the swap.
    const auto history_synced = [&] {
        if (state.history_text_valid && state.history_text == text) {
            return true;
        }

        state.undo.clear();
        state.redo.clear();
        state.history_text = text;
        state.history_text_valid = true;

        return false;
    };

    const auto move_to = [&](std::size_t offset, bool extend) {
        state.caret = offset;

        if (!extend) {
            state.anchor = offset;
        }

        moved = true;
    };

    if (focused) {
        result.focused = true;

        // The input method owns the keys while it is composing.
        if (frame.composition.empty()) {
            for (const key_event &key : frame.keys) {
                const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;
                const bool control = (key.modifiers & SDL_KMOD_CTRL) != 0;

                switch (key.keycode) {
                case SDLK_BACKSPACE:
                    if (erase_selection()) {
                        break;
                    }

                    if (state.caret > 0) {
                        const std::size_t begin =
                            utf8_previous(text, state.caret);

                        record();
                        text.erase(begin, state.caret - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                        moved = true;
                    }

                    break;
                case SDLK_DELETE:
                    if (erase_selection()) {
                        break;
                    }

                    if (state.caret < text.size()) {
                        const std::size_t end = utf8_next(text, state.caret);

                        record();
                        text.erase(state.caret, end - state.caret);
                        result.changed = true;
                        moved = true;
                    }

                    break;

                case SDLK_LEFT: {
                    std::size_t offset = 0;

                    if (control) {
                        // A logical-line jump, still landing on a boundary the
                        // wrapped rows paint; from a line start it steps back
                        // to the previous line instead of standing still.
                        std::size_t newline =
                            state.caret == 0
                                ? std::string_view::npos
                                : text.rfind('\n', state.caret - 1);

                        if (newline != std::string_view::npos &&
                            newline + 1 == state.caret) {
                            newline = newline == 0
                                          ? std::string_view::npos
                                          : text.rfind('\n', newline - 1);
                        }

                        offset =
                            newline == std::string_view::npos ? 0 : newline + 1;
                    } else {
                        const std::shared_ptr<const text_layout> layout =
                            layout_now();

                        const text_row_position position =
                            text_row_at(*layout, text, state.caret);

                        if (position.column > 0) {
                            offset = text_offset_at(
                                *layout, text, position.row,
                                utf8_previous(layout->lines[position.row],
                                              position.column));
                        } else if (position.row > 0) {
                            offset = text_offset_at(
                                *layout, text, position.row - 1,
                                layout->lines[position.row - 1].size());
                        }
                    }

                    move_to(offset, extend);
                    break;
                }

                case SDLK_RIGHT: {
                    std::size_t offset = text.size();

                    if (control) {
                        // From the newline itself the jump has to look past it,
                        // or pressing again at a line end would not move.
                        std::size_t newline = text.find('\n', state.caret);

                        if (newline == state.caret) {
                            newline = text.find('\n', state.caret + 1);
                        }

                        if (newline != std::string_view::npos) {
                            offset = newline;
                        }
                    } else {
                        const std::shared_ptr<const text_layout> layout =
                            layout_now();

                        const text_row_position position =
                            text_row_at(*layout, text, state.caret);

                        const std::string &row_text =
                            layout->lines[position.row];

                        if (position.column < row_text.size()) {
                            offset = text_offset_at(
                                *layout, text, position.row,
                                utf8_next(row_text, position.column));
                        } else if (position.row + 1 < layout->lines.size()) {
                            offset = text_offset_at(*layout, text,
                                                    position.row + 1, 0);
                        }
                    }

                    move_to(offset, extend);
                    break;
                }

                case SDLK_HOME: {
                    std::size_t offset = 0;

                    if (!control) {
                        const std::shared_ptr<const text_layout> layout =
                            layout_now();

                        const std::size_t row =
                            text_row_at(*layout, text, state.caret).row;

                        offset = text_offset_at(*layout, text, row, 0);
                    }

                    move_to(offset, extend);
                    break;
                }

                case SDLK_END: {
                    std::size_t offset = text.size();

                    if (!control) {
                        const std::shared_ptr<const text_layout> layout =
                            layout_now();

                        const std::size_t row =
                            text_row_at(*layout, text, state.caret).row;

                        offset = text_offset_at(*layout, text, row,
                                                layout->lines[row].size());
                    }

                    move_to(offset, extend);
                    break;
                }
                case SDLK_UP:
                case SDLK_DOWN: {
                    const std::shared_ptr<const text_layout> layout =
                        layout_now();

                    const text_row_position position =
                        text_row_at(*layout, text, state.caret);

                    const std::size_t target =
                        key.keycode == SDLK_UP
                            ? (position.row > 0 ? position.row - 1
                                                : position.row)
                            : (position.row + 1 < layout->lines.size()
                                   ? position.row + 1
                                   : position.row);

                    if (target != position.row) {
                        // The column is kept as an x position inside the old
                        // row, so the caret stays near its old place even
                        // though the wrapped row above may hold a different
                        // number of characters.
                        const float column = frame.text->caret_offset(
                            layout->lines[position.row], style,
                            position.column);

                        const std::size_t target_column =
                            frame.text->caret_index(layout->lines[target],
                                                    style, column);

                        move_to(text_offset_at(*layout, text, target,
                                               target_column),
                                extend);
                    }

                    break;
                }
                case SDLK_A:
                    if (control) {
                        state.anchor = 0;
                        state.caret = text.size();
                        moved = true;
                    }

                    break;
                case SDLK_C:
                case SDLK_X:
                    if (control && state.caret != state.anchor) {
                        const std::size_t begin =
                            std::min(state.caret, state.anchor);

                        const std::size_t end =
                            std::max(state.caret, state.anchor);

                        const std::string copied =
                            text.substr(begin, end - begin);

                        SDL_SetClipboardText(copied.c_str());

                        if (key.keycode == SDLK_X) {
                            erase_selection();
                        }
                    }

                    break;
                case SDLK_V:
                    if (control) {
                        char *clipboard = SDL_GetClipboardText();

                        if (clipboard != nullptr) {
                            // Windows hands the clipboard out with a carriage
                            // return before every newline, and the wrapped rows
                            // only know '\n', so they are dropped on the way in
                            // like the game's own multi-line fields do.
                            std::string pasted;

                            for (const char *value = clipboard; *value != '\0';
                                 ++value) {
                                if (*value != '\r') {
                                    pasted += *value;
                                }
                            }

                            if (insert(pasted)) {
                                result.changed = true;
                                moved = true;
                            }

                            SDL_free(clipboard);
                        }
                    }

                    break;
                case SDLK_Z:
                    if (control && history_synced() && !state.undo.empty()) {
                        replay(state.undo, state.redo);
                    }

                    break;
                case SDLK_Y:
                    if (control && history_synced() && !state.redo.empty()) {
                        replay(state.redo, state.undo);
                    }

                    break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    // A new line is a character of the text, not a submit.
                    if (insert("\n")) {
                        result.changed = true;
                        moved = true;
                    }

                    break;
                default:
                    break;
                }
            }
        }

        if (!frame.text_input.empty()) {
            // The input method never means to insert a carriage return, and
            // one would not be painted by any row, so it is dropped like a
            // pasted line break from another platform.
            std::string incoming;
            incoming.reserve(frame.text_input.size());

            for (const char value : frame.text_input) {
                if (value != '\r') {
                    incoming += value;
                }
            }

            frame.text_input.clear();

            if (insert(incoming)) {
                result.changed = true;
                moved = true;
            }
        }
    }

    // The layout after the last edit drives the scroll and the painting, and
    // the renderer reads the same cache entry, so both see identical rows.
    const std::shared_ptr<const text_layout> layout = layout_now();

    const float maximum = std::max(0.0f, layout->height - content.h);

    // The area takes the wheel only while focused and able to scroll, so an
    // idle or fully shown area leaves it to the region around it.
    if (focused && hot && frame.wheel != 0.0f && !frame.wheel_used &&
        maximum > 0.0f) {
        state.scroll -= frame.wheel * wheel_step;
        frame.wheel_used = true;
    }

    // A pan frame carries no synthetic click, so reacting to the gesture here
    // never also drags the selection or moves the caret.
    if (focused && hot && frame.touch.panning && maximum > 0.0f) {
        state.scroll -= frame.touch.pan_delta.y;
    }

    // A scroll region draws before this area runs, so it reads the claim of the
    // previous frame; the popup keeps the box alive across that read, and
    // `end_frame` drops it once no focused area republishes.
    if (focused && maximum > 0.0f) {
        frame.popups.push_back([&frame, box] { frame.text_scroll_area = box; });
    }

    if (focused && moved) {
        // The view follows the caret only on the frames it moved, or wheeling
        // away from it would snap the content back on every frame.
        const std::size_t row = text_row_at(*layout, text, state.caret).row;
        const float top = static_cast<float>(row) * row_step;

        if (top < state.scroll) {
            state.scroll = top;
        } else if (top + row_step > state.scroll + content.h) {
            state.scroll = top + row_step - content.h;
        }
    }

    state.scroll = std::clamp(state.scroll, 0.0f, maximum);
    state.scroll_shown = std::clamp(state.scroll_shown, 0.0f, maximum);

    if (std::fabs(state.scroll_shown - state.scroll) < scroll_snap) {
        state.scroll_shown = state.scroll;
    } else {
        state.scroll_shown = engine::core::ease(
            state.scroll_shown, state.scroll, frame.dt, scroll_rate);
    }

    const bool selecting = focused && state.caret != state.anchor;

    const float blink = caret_opacity(
        frame, state, focused || clicked, selecting,
        clicked || typed || !frame.composition.empty() || caret_restart(frame));

    frame.approach(state.focus, focused ? 1.0f : 0.0f, hover_speed);

    frame.draw->fill_rounded(
        box,
        mix(theme::input, theme::input_focus, state.focus).scaled_alpha(alpha),
        corners{theme::input_radius});

    const color stroke_color =
        enabled ? mix(theme::border, theme::border_focus, state.focus)
                : theme::border_disabled;

    frame.draw->stroke(box, stroke_color.scaled_alpha(alpha),
                       corners{theme::input_radius}, theme::stroke);

    frame.draw->push_clip(content);

    if (selecting) {
        const std::size_t begin = std::min(state.caret, state.anchor);
        const std::size_t end = std::max(state.caret, state.anchor);

        float row_top = content.y - state.scroll_shown;

        for (std::size_t row = 0; row < layout->lines.size(); ++row) {
            const std::string &row_text = layout->lines[row];

            const std::size_t row_begin = text_offset_at(*layout, text, row, 0);

            const std::size_t row_end =
                text_offset_at(*layout, text, row, row_text.size());

            float from = 0.0f;

            if (begin > row_begin) {
                from = begin <= row_end
                           ? frame.text->caret_offset(
                                 row_text, style,
                                 std::min(begin - row_begin, row_text.size()))
                           : content.w;
            }

            float to = 0.0f;

            if (end > row_end) {
                // The newline or the spaces a wrap dropped read as selected up
                // to the edge of the content, like an ordinary editor paints
                // the end of a wrapped line.
                to = content.w;
            } else if (end > row_begin) {
                to = frame.text->caret_offset(
                    row_text, style,
                    std::min(end - row_begin, row_text.size()));
            }

            if (to > from) {
                frame.draw->fill(
                    {content.x + from, row_top, to - from, row_step},

                    theme::accent.scaled_alpha(alpha));
            }

            row_top += row_step;
        }
    }

    text_style visible = style;
    visible.tint = theme::body_text.scaled_alpha(alpha);

    frame.text->draw(
        *frame.draw, text,
        {content.x, content.y - state.scroll_shown, content.w, layout->height},

        visible);

    const caret_spot spot =
        caret_spot_of(*frame.text, *layout, text, style, content,
                      state.scroll_shown, row_step, state.caret);

    if (!frame.composition.empty()) {
        frame.text->draw(
            *frame.draw, frame.composition,
            {content.x + spot.x, spot.top, content.w - spot.x, line}, visible);
    }

    if (focused) {
        frame.text_focus_id = id;
        frame.text_focus_box = box;
        frame.text_focus_cursor = content.x + spot.x - box.x;

        frame.text_focus_caret = {content.x + spot.x, spot.top, 1.0f, row_step};
    }

    if (blink > 0.0f) {
        frame.draw->fill({content.x + spot.x, spot.top, 1.0f, row_step},

                         theme::body_text.with_alpha(static_cast<std::uint8_t>(
                             std::lround(blink * 255.0f * alpha))));
    }

    frame.draw->pop_clip();

    if (result.changed) {
        state.history_text = text;
        state.history_text_valid = true;
    }

    return result;
}

} // namespace manotete::engine::ui
