#include "manotete/engine/ui/text_field_widget.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
using namespace widget_detail;

struct text_field_widget::impl {
    class frame *frame;
    surface_painter *painter;
    text_edit_buffer *buffer;

    impl(class frame &target, surface_painter &surface,
         text_edit_buffer &editing)
        : frame(&target), painter(&surface), buffer(&editing) {}

    static void refresh_password_mask(widget_state &state,
                                      const std::string &text) {
        const std::size_t codepoints =
            core::utf8_codepoints_before(text, text.size());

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

    [[nodiscard]] static std::size_t
    shown_offset(bool password, const std::string &text, std::size_t byte) {
        if (!password) {
            return byte;
        }

        return core::utf8_codepoints_before(text, byte) * 3U;
    }

    [[nodiscard]] static std::size_t text_offset(bool password,
                                                 const std::string &text,
                                                 std::size_t shown_byte) {
        if (!password) {
            return shown_byte;
        }

        return core::utf8_byte_at(text, shown_byte / 3U);
    }

    [[nodiscard]] std::size_t
    pointer_caret(const widget_state &state, const rect &content,
                  std::string_view shown, const text_style &style,
                  bool password, const std::string &text) const {
        const std::size_t shown_byte = painter->text().caret_index(
            shown, style,
            frame->pointer().mouse().x - content.x + state.scroll);

        return text_offset(password, text, shown_byte);
    }

    static void move_caret(std::uint32_t keycode, bool extend,
                           std::string &text, widget_state &state) {
        if (keycode == SDLK_LEFT) {
            state.caret = core::utf8_previous(text, state.caret);
        } else if (keycode == SDLK_RIGHT) {
            state.caret = core::utf8_next(text, state.caret);
        } else if (keycode == SDLK_HOME) {
            state.caret = 0;
        } else {
            state.caret = text.size();
        }

        if (!extend) {
            state.anchor = state.caret;
        }
    }

    static void clipboard_key(const key_event &key, std::string &text,
                              widget_state &state, std::size_t max_length,
                              text_charset charset, bool &changed) {
        switch (widget_detail::edit_command_of(key)) {
        case widget_detail::edit_command::SelectAll:
            text_edit_buffer::select_all(text, state);
            return;

        case widget_detail::edit_command::Paste: {
            const std::optional<std::string> pasted =
                text_edit_buffer::clipboard_text();

            if (pasted &&
                text_edit_buffer::text_insert(text, state.caret, state.anchor,
                                              *pasted, max_length, charset)) {
                changed = true;
            }

            return;
        }
        case widget_detail::edit_command::Copy:
        case widget_detail::edit_command::Cut:
            if (text_edit_buffer::copy_selection(text, state.caret,
                                                 state.anchor) &&
                widget_detail::edit_command_of(key) ==
                    widget_detail::edit_command::Cut &&
                text_edit_buffer::erase_selected_text(text, state.caret,
                                                      state.anchor)) {
                changed = true;
            }

            return;
        default:
            return;
        }
    }

    static void apply_field_key(const key_event &key, std::string &text,
                                widget_state &state, std::size_t max_length,
                                text_charset charset,
                                text_input_result &result) {
        const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;

        switch (key.keycode) {
        case SDLK_BACKSPACE:
            if (text_edit_buffer::erase_backward(text, state)) {
                result.changed = true;
            }

            break;
        case SDLK_DELETE:
            if (text_edit_buffer::erase_forward(text, state)) {
                result.changed = true;
            }

            break;
        case SDLK_LEFT:
        case SDLK_RIGHT:
        case SDLK_HOME:
        case SDLK_END:
            move_caret(key.keycode, extend, text, state);
            break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            result.submitted = true;
            break;
        default:
            clipboard_key(key, text, state, max_length, charset,
                          result.changed);

            break;
        }
    }

    void edit_focused_field(bool focused, std::string &text,
                            widget_state &state, std::size_t max_length,
                            text_charset charset,
                            text_input_result &result) const {
        if (!focused) {
            return;
        }

        result.focused = true;

        if (frame->keys().composition().empty()) {
            for (const key_event &key : frame->keys().keys()) {
                apply_field_key(key, text, state, max_length, charset, result);
            }
        }

        if (frame->keys().text_input().empty()) {
            return;
        }

        if (text_edit_buffer::text_insert(text, state.caret, state.anchor,
                                          frame->keys().text_input(),
                                          max_length, charset)) {
            result.changed = true;
        }

        frame->keys().clear_text_input();
    }

    static void follow_caret(widget_state &state, float caret_x, float width) {
        if (caret_x - state.scroll > width) {
            state.scroll = caret_x - width;
        }

        if (caret_x - state.scroll < 0.0F) {
            state.scroll = caret_x;
        }

        state.scroll = std::max(state.scroll, 0.0F);
    }

    void paint_selection(const widget_state &state, const rect &content,
                         std::string_view shown, const text_style &style,
                         bool password, const std::string &text,
                         float alpha) const {
        const widget_detail::text_selection span =
            widget_detail::selection_span(state.caret, state.anchor);

        const float from = painter->text().caret_offset(
            shown, style, shown_offset(password, text, span.begin));

        const float to = painter->text().caret_offset(
            shown, style, shown_offset(password, text, span.end));

        painter->draw().fill(
            {
                .x = content.x + from - state.scroll,
                .y = content.y - 2.0F,
                .w = to - from,
                .h = content.h + 4.0F,
            },
            theme::selection.scaled_alpha(alpha));
    }

    bool begin_pointer(widget_base &base, widget_id id, widget_state &state,
                       const rect &content, std::string_view shown,
                       const text_style &style, bool password,
                       const std::string &text, bool hot) const {
        bool clicked = false;

        if (hot && frame->pointer().buttons().pressed &&
            frame->focus().pressed_id() == 0) {
            base.begin_pointer_edit(id, state);
            clicked = true;

            const std::size_t landed =
                pointer_caret(state, content, shown, style, password, text);

            state.caret = landed;
            state.anchor = landed;
        }

        // The latch waits for the pointer to move away from where it went down;
        // measuring against the content origin latched every press inside the
        // box, so a plain click became a selection drag.
        base.update_drag_latch(id, state, true);

        if (state.dragging && frame->pointer().buttons().down) {
            const std::size_t dragged =
                pointer_caret(state, content, shown, style, password, text);

            state.caret = dragged;
        }

        base.release_pointer_edit(id, state);

        return clicked;
    }

    void draw_field(widget_id id, const rect &box, widget_state &state,
                    const rect &content, std::string_view shown,
                    const text_style &style, bool password,
                    const std::string &text, float caret,
                    const widget_detail::caret_paint &paint, bool focused,
                    float alpha) const {
        text_field_frame(box, state, focused, true, alpha);

        painter->draw().push_clip(content);

        if (paint.selecting) {
            paint_selection(state, content, shown, style, password, text,
                            alpha);
        }

        text_style visible = style;
        visible.tint = theme::body_text.scaled_alpha(alpha);

        painter->text().draw(painter->draw(), shown,
                             {
                                 .x = content.x - state.scroll,
                                 .y = content.y,
                                 .w = content.w + state.scroll,
                                 .h = content.h,
                             },
                             visible);

        // A password must not reveal the input method's provisional text.
        if (!frame->keys().composition().empty() && !password) {
            painter->text().draw(painter->draw(), frame->keys().composition(),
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
            publish_text_focus(id, box, caret_box);
        }

        painter->draw_caret(caret_box, paint.blink, alpha);

        painter->draw().pop_clip();
    }

    void text_field_frame(const rect &box, widget_state &state, bool focused,
                          bool enabled, float alpha) const {
        frame->approach(state.focus, {
                                         .target = focused ? 1.0F : 0.0F,
                                         .speed = widget_detail::hover_speed,
                                     });

        // The field owns its own enable glide because no pressable() drives
        // these states: a disabled field must fade to its disabled border the
        // way a disabled button does, not snap to it the frame the flag flips.
        if (!state.enabled_known) {
            state.enabled = enabled ? 1.0F : 0.0F;
            state.enabled_known = true;
        }

        frame->approach(state.enabled, {
                                           .target = enabled ? 1.0F : 0.0F,
                                           .speed = widget_detail::enable_speed,
                                       });

        painter->draw().fill_rounded(
            box,
            mix(theme::input, theme::input_focus, state.focus)
                .scaled_alpha(alpha),
            uniform_corners(theme::input_radius));

        const color stroke_color =
            mix(theme::border, theme::border_focus, state.focus);

        const float on = std::clamp(state.enabled, 0.0F, 1.0F);

        painter->draw().stroke(
            box,
            mix(theme::border_disabled, stroke_color, on).scaled_alpha(alpha),
            uniform_corners(theme::input_radius), theme::stroke);
    }

    void publish_text_focus(widget_id id, const rect &box,
                            const rect &caret_box) const {
        frame->focus().set_text_focus({
            .id = id,
            .box = box,
            .cursor = caret_box.x - box.x,
            .caret = caret_box,
        });
    }
};

text_field_widget::text_field_widget(frame &target, surface_painter &painter)
    : widget_base(target, painter),
      impl_(std::make_unique<impl>(target, painter, target.buffer())) {}

text_field_widget::~text_field_widget() = default;

text_input_result text_field_widget::text_input(widget_id id, const rect &box,
                                                std::string &text,
                                                std::size_t max_length,
                                                bool password, float opacity,
                                                text_charset charset) {
    widget_state &state = frame_.state(id);
    text_input_result result;

    text_edit_buffer::clamp_text_offsets(text, state);

    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    const text_style style =
        make_text_style(theme::body_size, theme::body_text, text_align::Left);

    const bool hot = frame_.hot(box);

    const bool focused = frame_.focus().focus_id() == id &&
                         frame_.focus().interactive() &&
                         !frame_.focus().blocked();

    text_edit_buffer::drop_idle_selection(state, focused);

    const rect content = widget_detail::text_content_box(box);

    if (password) {
        impl::refresh_password_mask(state, text);
    }

    const std::string_view shown =
        password ? std::string_view(state.mask) : std::string_view(text);

    const bool clicked = impl_->begin_pointer(*this, id, state, content, shown,
                                              style, password, text, hot);

    const bool typed = !frame_.keys().text_input().empty();

    impl_->edit_focused_field(focused, text, state, max_length, charset,
                              result);

    const widget_detail::caret_paint paint =
        caret_paint_of(state, focused, clicked, typed);

    const float caret_x = painter_.text().caret_offset(
        shown, style, impl::shown_offset(password, text, state.caret));

    impl::follow_caret(state, caret_x, content.w);

    impl_->draw_field(id, box, state, content, shown, style, password, text,
                      caret_x - state.scroll, paint, focused, alpha);

    return result;
}

void text_field_widget::text_field_frame(const rect &box, widget_state &state,
                                         bool focused, bool enabled,
                                         float alpha) {
    impl_->text_field_frame(box, state, focused, enabled, alpha);
}

void text_field_widget::publish_text_focus(widget_id id, const rect &box,
                                           const rect &caret_box) {
    impl_->publish_text_focus(id, box, caret_box);
}
} // namespace manotete::engine::ui
