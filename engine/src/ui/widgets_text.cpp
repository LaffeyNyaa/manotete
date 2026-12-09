#include <algorithm>
#include <cmath>
#include <cstddef>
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

    if (password) {
        const std::size_t codepoints =
            utf8_codepoints_before(text, text.size());

        if (state.mask_codepoints != codepoints) {
            state.mask.clear();
            state.mask.reserve(codepoints * 3u);

            for (std::size_t index = 0; index < codepoints; ++index) {
                state.mask += "\xE2\x80\xA2";
            }

            state.mask_codepoints = codepoints;
        }
    }

    const std::string_view shown =
        password ? std::string_view(state.mask) : std::string_view(text);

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

    // The typed flag has to be read before the input is consumed, or the caret
    // restart below would miss the frame the character arrives on.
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
        clicked || typed || !frame.composition.empty() || caret_restart(frame));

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

} // namespace manotete::engine::ui
