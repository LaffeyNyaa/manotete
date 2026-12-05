#include "mano/engine/ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/anim.h"
#include "mano/engine/core/utf8.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/widget_common.h"

namespace mano::engine::ui {

using namespace widget_detail;

using core::utf8_byte_at;
using core::utf8_codepoints_before;
using core::utf8_next;
using core::utf8_previous;

bool text_insert(std::string &text, std::size_t &caret, std::size_t &anchor,
                 std::string_view inserted, std::size_t max_length,
                 text_charset charset) {
    std::string filtered;
    std::string_view accepted = inserted;

    if (charset == text_charset::Digits) {
        for (const char value : inserted) {
            if (value >= '0' && value <= '9') {
                filtered += value;
            }
        }

        accepted = filtered;
    }

    if (accepted.empty()) {
        return false;
    }

    const std::size_t begin = std::min(std::min(caret, anchor), text.size());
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
    if (state.caret > text.size()) {
        state.caret = text.size();
    }

    if (state.anchor > text.size()) {
        state.anchor = text.size();
    }

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const float padding = text_box_padding_x;
    const float vertical = text_box_padding_y;

    const text_style style =
        make_text_style(18, theme::body_text, text_align::Left);

    const bool hot = frame.hot(box);
    bool clicked = false;

    const bool focused =
        frame.focus_id == id && frame.interactive && !frame.blocked;

    // A field that lost the focus must drop its selection, or the highlight
    // would outlive the editing session and paint over an idle field.
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }

    const rect content = box.inset(padding, vertical, padding, vertical);

    std::string masked;

    if (password) {
        masked.reserve(text.size() * 3u);

        for (std::size_t index = 0; index < text.size();) {
            index = utf8_next(text, index);
            masked += "\xE2\x80\xA2";
        }
    }

    const std::string_view shown = password ? masked : std::string_view(text);

    // The field edits byte offsets of the real text but lays out the bullets.
    const auto shown_caret = [&](std::size_t byte) {
        return password ? utf8_codepoints_before(text, byte) * 3u : byte;
    };

    const auto text_caret = [&](std::size_t shown_byte) {
        return password ? utf8_byte_at(text, shown_byte / 3u) : shown_byte;
    };

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        frame.focus_id = id;
        frame.focus_clicked = true;
        clicked = true;

        state.caret = text_caret(frame.text->caret_index(
            shown, style, frame.mouse.x - content.x + state.scroll));

        state.anchor = state.caret;
        state.dragging = false;
    }

    if (frame.pressed_id == id && frame.mouse_down && !state.dragging &&
        std::abs(frame.mouse.x - content.x) > 2.0f) {
        state.dragging = true;
    }

    if (state.dragging && frame.mouse_down) {
        state.caret = text_caret(frame.text->caret_index(
            shown, style, frame.mouse.x - content.x + state.scroll));
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        state.dragging = false;
    }

    // The text input is cleared below while the field consumes it, but the
    // caret still has to restart on the same frame the text arrives.
    const bool typed = !frame.text_input.empty();

    if (focused) {
        result.focused = true;

        // The input method owns the keys while it is composing.
        if (frame.composition.empty()) {
            for (const key_event &key : frame.keys) {
                const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;

                switch (key.keycode) {
                case SDLK_BACKSPACE:
                    if (state.caret != state.anchor) {
                        const std::size_t begin =
                            std::min(state.caret, state.anchor);

                        const std::size_t end =
                            std::max(state.caret, state.anchor);

                        text.erase(begin, end - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                    } else if (state.caret > 0) {
                        const std::size_t begin =
                            utf8_previous(text, state.caret);

                        text.erase(begin, state.caret - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                    }

                    break;
                case SDLK_DELETE:
                    if (state.caret != state.anchor) {
                        const std::size_t begin =
                            std::min(state.caret, state.anchor);

                        const std::size_t end =
                            std::max(state.caret, state.anchor);

                        text.erase(begin, end - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                    } else if (state.caret < text.size()) {
                        const std::size_t end = utf8_next(text, state.caret);
                        text.erase(state.caret, end - state.caret);
                        result.changed = true;
                    }

                    break;
                case SDLK_LEFT:
                    state.caret = utf8_previous(text, state.caret);

                    if (!extend) {
                        state.anchor = state.caret;
                    }

                    break;
                case SDLK_RIGHT:
                    state.caret = utf8_next(text, state.caret);

                    if (!extend) {
                        state.anchor = state.caret;
                    }

                    break;
                case SDLK_HOME:
                    state.caret = 0;

                    if (!extend) {
                        state.anchor = 0;
                    }

                    break;
                case SDLK_END:
                    state.caret = text.size();

                    if (!extend) {
                        state.anchor = text.size();
                    }

                    break;
                case SDLK_A:
                    if ((key.modifiers & SDL_KMOD_CTRL) != 0) {
                        state.anchor = 0;
                        state.caret = text.size();
                    }

                    break;
                case SDLK_C:
                case SDLK_X:
                    if ((key.modifiers & SDL_KMOD_CTRL) != 0 &&
                        state.caret != state.anchor) {
                        const std::size_t begin =
                            std::min(state.caret, state.anchor);

                        const std::size_t end =
                            std::max(state.caret, state.anchor);

                        const std::string copied =
                            text.substr(begin, end - begin);

                        SDL_SetClipboardText(copied.c_str());

                        if (key.keycode == SDLK_X) {
                            text.erase(begin, end - begin);
                            state.caret = begin;
                            state.anchor = begin;
                            result.changed = true;
                        }
                    }

                    break;
                case SDLK_V:
                    if ((key.modifiers & SDL_KMOD_CTRL) != 0) {
                        char *clipboard = SDL_GetClipboardText();

                        if (clipboard != nullptr) {
                            const std::string_view pasted(clipboard);

                            if (text_insert(text, state.caret, state.anchor,
                                            pasted, max_length, charset)) {
                                result.changed = true;
                            }

                            SDL_free(clipboard);
                        }
                    }

                    break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    result.submitted = true;
                    break;
                default:
                    break;
                }
            }
        }

        if (!frame.text_input.empty()) {
            if (text_insert(text, state.caret, state.anchor, frame.text_input,
                            max_length, charset)) {
                result.changed = true;
            }

            frame.text_input.clear();
        }
    }

    const bool selecting = focused && state.caret != state.anchor;

    const float blink = caret_opacity(
        frame, state, focused || clicked, selecting,
        clicked || !frame.keys.empty() || typed || !frame.composition.empty());

    const float caret_x =
        frame.text->caret_offset(shown, style, shown_caret(state.caret));

    if (caret_x - state.scroll > content.w) {
        state.scroll = caret_x - content.w;
    }

    if (caret_x - state.scroll < 0.0f) {
        state.scroll = caret_x;
    }

    if (state.scroll < 0.0f) {
        state.scroll = 0.0f;
    }

    const float caret = caret_x - state.scroll;

    frame.approach(state.focus, focused ? 1.0f : 0.0f, hover_speed);

    frame.draw->fill_rounded(
        box,
        mix(theme::input, theme::input_focus, state.focus).scaled_alpha(alpha),
        corners{theme::input_radius});

    frame.draw->stroke(box,
                       mix(theme::border, theme::border_focus, state.focus)
                           .scaled_alpha(alpha),
                       corners{theme::input_radius}, theme::stroke);

    frame.draw->push_clip(content);

    if (selecting) {
        const std::size_t begin = std::min(state.caret, state.anchor);
        const std::size_t end = std::max(state.caret, state.anchor);

        const float from =
            frame.text->caret_offset(shown, style, shown_caret(begin));

        const float to =
            frame.text->caret_offset(shown, style, shown_caret(end));

        frame.draw->fill({content.x + from - state.scroll, content.y - 2.0f,
                          to - from, content.h + 4.0f},

                         theme::accent.scaled_alpha(alpha));
    }

    text_style visible = style;
    visible.tint = theme::body_text.scaled_alpha(alpha);

    frame.text->draw(*frame.draw, shown,

                     {content.x - state.scroll, content.y,
                      content.w + state.scroll, content.h},

                     visible);

    // A password must not reveal the input method's provisional text.
    if (!frame.composition.empty() && !password) {
        frame.text->draw(*frame.draw, frame.composition,
                         {content.x + caret, content.y, content.w, content.h},

                         visible);
    }

    if (focused) {
        frame.text_focus_id = id;
        frame.text_focus_box = box;
        frame.text_focus_cursor = content.x + caret - box.x;

        frame.text_focus_caret = {content.x + caret, content.y, 1.0f,
                                  content.h};
    }

    if (blink > 0.0f) {
        frame.draw->fill({content.x + caret, content.y, 1.0f, content.h},

                         theme::body_text.with_alpha(static_cast<std::uint8_t>(
                             std::lround(blink * 255.0f * alpha))));
    }

    frame.draw->pop_clip();

    return result;
}

std::vector<std::size_t> text_line_starts(std::string_view text) {
    std::vector<std::size_t> starts;
    starts.push_back(0);

    for (std::size_t index = text.find('\n'); index != std::string_view::npos;
         index = text.find('\n', index + 1)) {
        starts.push_back(index + 1);
    }

    return starts;
}

std::size_t text_line_index(const std::vector<std::size_t> &starts,
                            std::size_t offset) {
    const auto upper = std::upper_bound(starts.begin(), starts.end(), offset);

    if (upper == starts.begin()) {
        return 0;
    }

    return static_cast<std::size_t>(upper - starts.begin()) - 1;
}

std::string_view text_line_text(std::string_view text,
                                const std::vector<std::size_t> &starts,
                                std::size_t line) {
    if (line >= starts.size()) {
        return {};
    }

    const std::size_t begin = starts[line];

    const std::size_t end =
        line + 1 < starts.size() ? starts[line + 1] - 1 : text.size();

    return text.substr(begin, end - begin);
}

float text_area_height(frame_state &frame, std::string_view text, float width,
                       const text_style &style) {
    const float line = frame.text->line_height(style);
    const std::vector<std::size_t> starts = text_line_starts(text);

    float total = 0.0f;

    for (std::size_t row = 0; row < starts.size(); ++row) {
        total += std::max(frame.text->measure_height(
                              text_line_text(text, starts, row), style, width),
                          line);
    }

    return total;
}

text_input_result text_area(frame_state &frame, widget_id id, const rect &box,
                            std::string &text, std::size_t max_length,
                            float opacity) {
    widget_state &state = frame.state(id);
    text_input_result result;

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
        frame.focus_id == id && frame.interactive && !frame.blocked;

    // A field that lost the focus must drop its selection, or the highlight
    // would outlive the editing session and paint over an idle field.
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }

    const rect content =
        box.inset(padding, text_box_padding_y, padding, text_box_padding_y);

    const float line = frame.text->line_height(style);

    const auto measure_rows = [&](const std::vector<std::size_t> &row_starts) {
        std::vector<float> row_heights;
        row_heights.reserve(row_starts.size());

        for (std::size_t row = 0; row < row_starts.size(); ++row) {
            row_heights.push_back(std::max(
                frame.text->measure_height(
                    text_line_text(text, row_starts, row), style, content.w),
                line));
        }

        return row_heights;
    };

    std::vector<std::size_t> starts = text_line_starts(text);
    std::vector<float> heights = measure_rows(starts);

    // A pointer position maps through the shown offset, because the user aims
    // at the pixels drawn last frame, not at the target the scroll is still
    // gliding towards.
    const auto caret_at = [&](const point &at) {
        std::size_t row = 0;
        float top = content.y - state.scroll_shown;

        while (row + 1 < starts.size() && at.y >= top + heights[row]) {
            top += heights[row];
            ++row;
        }

        return starts[row] +
               frame.text->caret_index(text_line_text(text, starts, row), style,
                                       at.x - content.x);
    };

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        frame.focus_id = id;
        frame.focus_clicked = true;
        clicked = true;

        state.caret = caret_at(frame.mouse);
        state.anchor = state.caret;
        state.dragging = false;
        moved = true;
    }

    // The drag latch needs movement on either axis, or a purely vertical drag
    // across a wrapped row would not extend the selection.
    if (frame.pressed_id == id && frame.mouse_down && !state.dragging &&
        (std::abs(frame.mouse.x - content.x) > 2.0f ||
         std::abs(frame.mouse.y - content.y) > 2.0f)) {
        state.dragging = true;
    }

    if (state.dragging && frame.mouse_down && frame.pressed_id == id) {
        state.caret = caret_at(frame.mouse);
        moved = true;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        state.dragging = false;
    }

    // The text input is cleared below while the area consumes it, but the
    // caret still has to restart on the same frame the text arrives.
    const bool typed = !frame.text_input.empty();

    if (focused) {
        result.focused = true;

        // The input method owns the keys while it is composing.
        if (frame.composition.empty()) {
            for (const key_event &key : frame.keys) {
                const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;
                const bool control = (key.modifiers & SDL_KMOD_CTRL) != 0;

                // A new line reflows every row after the caret, so the row
                // map has to follow each edit before the next key reads it.
                starts = text_line_starts(text);

                switch (key.keycode) {
                case SDLK_BACKSPACE:
                    if (state.caret != state.anchor) {
                        const std::size_t begin =
                            std::min(state.caret, state.anchor);

                        const std::size_t end =
                            std::max(state.caret, state.anchor);

                        text.erase(begin, end - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                        moved = true;
                    } else if (state.caret > 0) {
                        const std::size_t begin =
                            utf8_previous(text, state.caret);

                        text.erase(begin, state.caret - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                        moved = true;
                    }

                    break;
                case SDLK_DELETE:
                    if (state.caret != state.anchor) {
                        const std::size_t begin =
                            std::min(state.caret, state.anchor);

                        const std::size_t end =
                            std::max(state.caret, state.anchor);

                        text.erase(begin, end - begin);
                        state.caret = begin;
                        state.anchor = begin;
                        result.changed = true;
                        moved = true;
                    } else if (state.caret < text.size()) {
                        const std::size_t end = utf8_next(text, state.caret);
                        text.erase(state.caret, end - state.caret);
                        result.changed = true;
                        moved = true;
                    }

                    break;
                case SDLK_LEFT:
                    // The row map treats a caret sitting on a newline as the
                    // end of the line it terminates, so Ctrl+Left jumps to the
                    // start of that line instead of the previous one's end.
                    state.caret =
                        control ? starts[text_line_index(starts, state.caret)]
                                : utf8_previous(text, state.caret);

                    if (!extend) {
                        state.anchor = state.caret;
                    }

                    moved = true;
                    break;
                case SDLK_RIGHT:
                    if (control) {
                        const std::size_t row =
                            text_line_index(starts, state.caret);

                        state.caret = row + 1 < starts.size()
                                          ? starts[row + 1] - 1
                                          : text.size();
                    } else {
                        state.caret = utf8_next(text, state.caret);
                    }

                    if (!extend) {
                        state.anchor = state.caret;
                    }

                    moved = true;
                    break;

                case SDLK_HOME: {
                    const std::size_t row =
                        text_line_index(starts, state.caret);

                    state.caret = starts[row];

                    if (!extend) {
                        state.anchor = state.caret;
                    }

                    moved = true;
                    break;
                }

                case SDLK_END: {
                    const std::size_t row =
                        text_line_index(starts, state.caret);

                    state.caret = row + 1 < starts.size() ? starts[row + 1] - 1
                                                          : text.size();

                    if (!extend) {
                        state.anchor = state.caret;
                    }

                    moved = true;
                    break;
                }
                case SDLK_UP:
                case SDLK_DOWN: {
                    const std::size_t row =
                        text_line_index(starts, state.caret);

                    const std::size_t target =
                        key.keycode == SDLK_UP
                            ? (row > 0 ? row - 1 : row)
                            : (row + 1 < starts.size() ? row + 1 : row);

                    if (target != row) {
                        // The column is kept as an advance within the old row,
                        // so the caret lands near its old position even though
                        // the rows wrap differently.
                        const float column = frame.text->caret_offset(
                            text_line_text(text, starts, row), style,
                            state.caret - starts[row]);

                        const std::string_view target_text =
                            text_line_text(text, starts, target);

                        state.caret =
                            starts[target] +
                            frame.text->caret_index(target_text, style, column);

                        if (!extend) {
                            state.anchor = state.caret;
                        }

                        moved = true;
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
                            text.erase(begin, end - begin);
                            state.caret = begin;
                            state.anchor = begin;
                            result.changed = true;
                            moved = true;
                        }
                    }

                    break;
                case SDLK_V:
                    if (control) {
                        char *clipboard = SDL_GetClipboardText();

                        if (clipboard != nullptr) {
                            // Windows hands the clipboard out with a carriage
                            // return before every newline, and the row map
                            // only knows '\n', so they are dropped on the way
                            // in like the game's own multi-line fields do.
                            std::string pasted;

                            for (const char *value = clipboard; *value != '\0';
                                 ++value) {
                                if (*value != '\r') {
                                    pasted += *value;
                                }
                            }

                            if (text_insert(text, state.caret, state.anchor,
                                            pasted, max_length,
                                            text_charset::Any)) {
                                result.changed = true;
                                moved = true;
                            }

                            SDL_free(clipboard);
                        }
                    }

                    break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    // A new line is a character of the text, not a submit.
                    if (text_insert(text, state.caret, state.anchor, "\n",
                                    max_length, text_charset::Any)) {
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
            // one would break the row map, so it is dropped like a pasted
            // line break from another platform.
            std::string incoming;
            incoming.reserve(frame.text_input.size());

            for (const char value : frame.text_input) {
                if (value != '\r') {
                    incoming += value;
                }
            }

            frame.text_input.clear();

            if (text_insert(text, state.caret, state.anchor, incoming,
                            max_length, text_charset::Any)) {
                result.changed = true;
                moved = true;
            }
        }
    }

    starts = text_line_starts(text);
    heights = measure_rows(starts);

    // The public height helper shares the exact per-row formula, so a caller
    // that sizes or guards a box around this text agrees with what the widget
    // scrolls.
    const float total = text_area_height(frame, text, content.w, style);

    const float maximum = std::max(0.0f, total - content.h);

    // The area takes the wheel only while focused and able to scroll, so an
    // idle or fully shown area leaves it to the region around it.
    if (focused && hot && frame.wheel != 0.0f && !frame.wheel_used &&
        maximum > 0.0f) {
        state.scroll -= frame.wheel * wheel_step;
        frame.wheel_used = true;
    }

    if (focused && moved) {
        // The view follows the caret only on the frames it moved, or wheeling
        // away from it would snap the content back on every frame.
        const std::size_t row = text_line_index(starts, state.caret);

        float top = 0.0f;

        for (std::size_t above = 0; above < row; ++above) {
            top += heights[above];
        }

        if (top - state.scroll < 0.0f) {
            state.scroll = top;
        } else if (top + heights[row] - state.scroll > content.h) {
            state.scroll = top + heights[row] - content.h;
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
        clicked || !frame.keys.empty() || typed || !frame.composition.empty());

    frame.approach(state.focus, focused ? 1.0f : 0.0f, hover_speed);

    frame.draw->fill_rounded(
        box,
        mix(theme::input, theme::input_focus, state.focus).scaled_alpha(alpha),
        corners{theme::input_radius});

    frame.draw->stroke(box,
                       mix(theme::border, theme::border_focus, state.focus)
                           .scaled_alpha(alpha),
                       corners{theme::input_radius}, theme::stroke);

    frame.draw->push_clip(content);

    const std::size_t begin = std::min(state.caret, state.anchor);
    const std::size_t end = std::max(state.caret, state.anchor);

    if (selecting) {
        const std::size_t first = text_line_index(starts, begin);
        const std::size_t last = text_line_index(starts, end - 1);

        float row_top = content.y - state.scroll_shown;

        for (std::size_t row = 0; row < starts.size(); ++row) {
            const std::string_view row_text = text_line_text(text, starts, row);

            if (row >= first && row <= last) {
                const float from =
                    row == first
                        ? frame.text->caret_offset(
                              row_text, style,
                              std::min(begin - starts[row], row_text.size()))
                        : 0.0f;

                const float to =
                    row == last
                        ? frame.text->caret_offset(
                              row_text, style,
                              std::min(end - starts[row], row_text.size()))
                        : content.w;

                frame.draw->fill(
                    {content.x + from, row_top, to - from, heights[row]},

                    theme::accent.scaled_alpha(alpha));
            }

            row_top += heights[row];
        }
    }

    text_style visible = style;
    visible.tint = theme::body_text.scaled_alpha(alpha);

    {
        float row_top = content.y - state.scroll_shown;

        for (std::size_t row = 0; row < starts.size(); ++row) {
            const std::string_view row_text = text_line_text(text, starts, row);

            frame.text->draw(*frame.draw, row_text,
                             {content.x, row_top, content.w, heights[row]},

                             visible);

            row_top += heights[row];
        }
    }

    const std::size_t caret_row = text_line_index(starts, state.caret);

    const std::string_view caret_text = text_line_text(text, starts, caret_row);

    const float caret_x = frame.text->caret_offset(
        caret_text, style,
        std::min(state.caret - starts[caret_row], caret_text.size()));

    float caret_top = content.y - state.scroll_shown;

    for (std::size_t row = 0; row < caret_row; ++row) {
        caret_top += heights[row];
    }

    if (!frame.composition.empty()) {
        frame.text->draw(
            *frame.draw, frame.composition,
            {content.x + caret_x, caret_top, content.w - caret_x, line},

            visible);
    }

    if (focused) {
        frame.text_focus_id = id;
        frame.text_focus_box = box;
        frame.text_focus_cursor = content.x + caret_x - box.x;

        frame.text_focus_caret = {content.x + caret_x, caret_top, 1.0f, line};
    }

    if (blink > 0.0f) {
        frame.draw->fill({content.x + caret_x, caret_top, 1.0f, line},

                         theme::body_text.with_alpha(static_cast<std::uint8_t>(
                             std::lround(blink * 255.0f * alpha))));
    }

    frame.draw->pop_clip();

    return result;
}

} // namespace mano::engine::ui
