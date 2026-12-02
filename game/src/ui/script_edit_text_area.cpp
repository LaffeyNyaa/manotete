#include "mano/game/ui/script_edit_text_area.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/utf8.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/text/utf8.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui::script_edit {

namespace {

using engine::core::utf8_next;
using engine::core::utf8_previous;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::key_event;
using engine::ui::make_text_style;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_state;

constexpr float text_area_padding_x = 12.0f;
constexpr float text_area_padding_y = 6.0f;
constexpr float text_area_line = 24.0f;
constexpr std::size_t text_area_capacity = 8192;

/** The line start offsets of the edited text, rescanned only when the text
    changed since the last scan. */
const std::vector<std::size_t> &line_starts_of(script_state &state) {
    if (!state.line_starts.empty() &&
        state.line_starts_text == state.line_text) {
        return state.line_starts;
    }

    state.line_starts_text.assign(state.line_text);
    state.line_starts.clear();
    state.line_starts.push_back(0);

    for (std::size_t index = 0; index < state.line_text.size(); ++index) {
        if (state.line_text[index] == '\n') {
            state.line_starts.push_back(index + 1);
        }
    }

    return state.line_starts;
}

std::string_view line_text(std::string_view text,
                           const std::vector<std::size_t> &starts,
                           std::size_t line) {
    const std::size_t begin = starts[line];

    const std::size_t end =
        line + 1 < starts.size() ? starts[line + 1] - 1 : text.size();

    return text.substr(begin, end - begin);
}

std::size_t line_of(const std::vector<std::size_t> &starts,
                    std::size_t offset) {
    std::size_t line = 0;

    while (line + 1 < starts.size() && starts[line + 1] <= offset) {
        ++line;
    }

    return line;
}

std::string clipboard_text() {
    char *raw = SDL_GetClipboardText();
    std::string value = raw != nullptr ? std::string(raw) : std::string();

    if (raw != nullptr) {
        SDL_free(raw);
    }

    return value;
}

/** Pins both edit offsets to the text: the editor can swap in a shorter line
    while the widget keeps the caret of the old one, and a stale offset would
    make the next edit throw. */
void clamp_offsets(widget_state &state, std::size_t length) {
    state.caret = std::min(state.caret, length);
    state.anchor = std::min(state.anchor, length);
}

/** `value` cut to `room` bytes without splitting a code point, with the
    carriage returns other platforms paste dropped. */
std::string insertable(std::string_view value, std::size_t room) {
    const std::size_t limit = text::utf8_prefix_length(value, room);

    std::string cleaned;
    cleaned.reserve(limit);

    for (const char item : value.substr(0, limit)) {
        if (item != '\r') {
            cleaned.push_back(item);
        }
    }

    return cleaned;
}

void place_caret(const frame_state &frame, const rect &content,
                 const text_style &style, const std::string &text,
                 const std::vector<std::size_t> &starts, widget_state &state) {
    std::size_t line = 0;
    float top = content.y - state.scroll;

    while (line + 1 < starts.size()) {
        const float height = frame.text->measure_height(
            line_text(text, starts, line), style, content.w);

        if (frame.mouse.y < top + height) {
            break;
        }

        top += height;
        ++line;
    }

    state.caret = starts[line] +
                  frame.text->caret_index(line_text(text, starts, line), style,
                                          frame.mouse.x - content.x);

    state.anchor = state.caret;
}

bool edit_text(frame_state &frame, script_state &editor,
               const text_style &style, widget_state &state) {
    std::string &text = editor.line_text;
    bool changed = false;

    auto erase_selection = [&] {
        const std::size_t begin = std::min(state.caret, state.anchor);
        const std::size_t end = std::max(state.caret, state.anchor);

        if (begin == end) {
            return false;
        }

        text.erase(begin, end - begin);
        state.caret = begin;
        state.anchor = begin;
        changed = true;

        return true;
    };

    auto insert = [&](std::string_view value) {
        if (value.empty()) {
            return;
        }

        erase_selection();

        const std::size_t room = text.size() < text_area_capacity
                                     ? text_area_capacity - text.size()
                                     : 0;

        const std::string cleaned = insertable(value, room);

        text.insert(state.caret, cleaned);
        state.caret += cleaned.size();
        state.anchor = state.caret;
        changed = true;
    };

    // The input method owns the keys while it is composing.
    if (frame.composition.empty()) {
        for (const key_event &key : frame.keys) {
            const bool select = (key.modifiers & SDL_KMOD_SHIFT) != 0;
            const bool command = (key.modifiers & SDL_KMOD_CTRL) != 0;

            const std::vector<std::size_t> &starts = line_starts_of(editor);
            const std::size_t line = line_of(starts, state.caret);

            switch (key.keycode) {
            case SDLK_BACKSPACE:
                if (!erase_selection() && state.caret > 0) {
                    const std::size_t begin = utf8_previous(text, state.caret);

                    text.erase(begin, state.caret - begin);
                    state.caret = begin;
                    state.anchor = begin;
                    changed = true;
                }

                break;
            case SDLK_DELETE:
                if (!erase_selection() && state.caret < text.size()) {
                    const std::size_t end = utf8_next(text, state.caret);

                    text.erase(state.caret, end - state.caret);
                    changed = true;
                }

                break;
            case SDLK_LEFT:
                if (command) {
                    state.caret = starts[line];
                } else {
                    state.caret = utf8_previous(text, state.caret);
                }

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_RIGHT:
                if (command) {
                    state.caret = line + 1 < starts.size()
                                      ? starts[line + 1] - 1
                                      : text.size();
                } else {
                    state.caret = utf8_next(text, state.caret);
                }

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_UP:
            case SDLK_DOWN: {
                if (key.keycode == SDLK_UP && line == 0) {
                    break;
                }

                if (key.keycode == SDLK_DOWN && line + 1 >= starts.size()) {
                    break;
                }

                const std::size_t column = state.caret - starts[line];

                const float x = frame.text->caret_offset(
                    line_text(text, starts, line), style, column);

                const std::size_t target =
                    key.keycode == SDLK_UP ? line - 1 : line + 1;

                state.caret = starts[target] +
                              frame.text->caret_index(
                                  line_text(text, starts, target), style, x);

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            }
            case SDLK_HOME:
                state.caret = starts[line];

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_END:
                state.caret = line + 1 < starts.size() ? starts[line + 1] - 1
                                                       : text.size();

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_A:
                if (command) {
                    state.anchor = 0;
                    state.caret = text.size();
                }

                break;
            case SDLK_C:
            case SDLK_X:
                if (command && state.caret != state.anchor) {
                    const std::size_t begin =
                        std::min(state.caret, state.anchor);

                    const std::size_t end = std::max(state.caret, state.anchor);

                    SDL_SetClipboardText(
                        std::string(text.substr(begin, end - begin)).c_str());

                    if (key.keycode == SDLK_X) {
                        erase_selection();
                    }
                }

                break;
            case SDLK_V:
                if (command) {
                    insert(clipboard_text());
                }

                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                erase_selection();

                if (text.size() < text_area_capacity) {
                    text.insert(state.caret, 1, '\n');
                    ++state.caret;
                    state.anchor = state.caret;
                    changed = true;
                }

                break;
            default:
                break;
            }
        }
    }

    if (!frame.text_input.empty()) {
        insert(frame.text_input);
        frame.text_input.clear();
    }

    return changed;
}

} // namespace

bool chrome_text_area(frame_state &frame, widget_id id, const rect &box,
                      script_state &editor, bool enabled, float alpha) {
    widget_state &state = frame.state(id);
    std::string &text = editor.line_text;
    const bool hot = frame.hot(box) && enabled;
    bool clicked = false;

    const bool focused =
        enabled && frame.focus_id == id && frame.interactive && !frame.blocked;

    const rect content =
        box.inset(engine::ui::theme::stroke + text_area_padding_x,
                  engine::ui::theme::stroke + text_area_padding_y,
                  engine::ui::theme::stroke + text_area_padding_x,
                  engine::ui::theme::stroke + text_area_padding_y);

    text_style style =
        make_text_style(18, engine::ui::theme::body_text.scaled_alpha(alpha),
                        text_align::Left, text_area_line);

    style.wrap = true;

    clamp_offsets(state, text.size());

    // An unfocused field drops its selection, or a click elsewhere leaves a
    // hidden range to erase on the next edit.
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }

    if (frame.mouse_pressed && frame.pressed_id == 0 && !hot &&
        frame.focus_id == id) {
        frame.focus_id = 0;
    }

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        frame.focus_id = id;
        frame.focus_clicked = true;
        clicked = true;

        place_caret(frame, content, style, text, line_starts_of(editor), state);
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
    }

    bool changed = false;

    if (focused) {
        changed = edit_text(frame, editor, style, state);
        clamp_offsets(state, text.size());
    }

    const bool selecting = focused && state.caret != state.anchor;

    const float blink = engine::ui::caret_opacity(
        frame, state, focused || clicked, selecting,
        clicked || !frame.keys.empty() || !frame.text_input.empty() ||
            !frame.composition.empty());

    frame.approach(state.focus, focused ? 1.0f : 0.0f, 8.0f);

    color face = engine::ui::theme::input;
    color line = engine::ui::theme::border;

    if (!enabled) {
        line = engine::ui::theme::border_disabled;
    } else {
        face = engine::ui::mix(engine::ui::theme::input,
                               engine::ui::theme::input_focus, state.focus);

        line = engine::ui::mix(engine::ui::theme::border,
                               engine::ui::theme::border_focus, state.focus);
    }

    const corners radius{engine::ui::theme::input_radius};

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);

    frame.draw->stroke(box, line.scaled_alpha(alpha), radius,
                       engine::ui::theme::stroke);

    frame.draw->push_clip(content);

    const std::vector<std::size_t> &starts = line_starts_of(editor);
    float y = content.y - state.scroll;
    float caret_top = 0.0f;
    const std::size_t caret_line = line_of(starts, state.caret);

    for (std::size_t row = 0; row < starts.size(); ++row) {
        const std::string_view segment = line_text(text, starts, row);

        if (row == caret_line) {
            caret_top = y;
        }

        frame.text->draw(*frame.draw, segment,
                         {content.x, y, content.w, text_area_line * 64.0f},

                         style);

        const float height =
            frame.text->measure_height(segment, style, content.w);

        y += std::max(height, text_area_line);
    }

    const float total = y - content.y + state.scroll;
    const float maximum = std::max(0.0f, total - content.h);

    if (focused) {
        const float caret_bottom = caret_top + text_area_line;

        // `caret_top` already carries the current scroll, so only the part that
        // falls outside the box moves the scroll offset.
        if (caret_top < content.y) {
            state.scroll -= content.y - caret_top;
        } else if (caret_bottom > content.bottom()) {
            state.scroll += caret_bottom - content.bottom();
        }
    }

    state.scroll = std::clamp(state.scroll, 0.0f, maximum);

    const std::size_t column = state.caret - starts[caret_line];

    const float x = frame.text->caret_offset(
        line_text(text, starts, caret_line), style, column);

    if (focused) {
        frame.text_focus_id = id;
        frame.text_focus_box = box;
        frame.text_focus_cursor = content.x + x - box.x;

        frame.text_focus_caret = {content.x + x, caret_top - state.scroll, 1.0f,
                                  text_area_line};

        if (!frame.composition.empty()) {
            frame.text->draw(*frame.draw, frame.composition,

                             {content.x + x, caret_top - state.scroll,
                              content.w - x, text_area_line},

                             style);
        }
    }

    if (blink > 0.0f) {
        frame.draw->fill(
            {content.x + x, caret_top - state.scroll, 1.0f, text_area_line},

            engine::ui::theme::body_text.scaled_alpha(alpha * blink));
    }

    frame.draw->pop_clip();

    return changed;
}

} // namespace mano::game::ui::script_edit
