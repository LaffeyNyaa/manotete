#include "manotete/engine/ui/text_edit_buffer.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"

namespace manotete::engine::ui {
struct text_edit_buffer::impl {
    class frame *owner;

    explicit impl(class frame &target) : owner(&target) {}
};

text_edit_buffer::text_edit_buffer(frame &owner)
    : impl_(std::make_unique<impl>(owner)) {}

text_edit_buffer::~text_edit_buffer() = default;

void text_edit_buffer::clamp_text_offsets(std::string_view text,
                                          widget_state &state) {
    state.caret = std::min(state.caret, text.size());
    state.anchor = std::min(state.anchor, text.size());
}

void text_edit_buffer::drop_idle_selection(widget_state &state, bool focused) {
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }
}

bool text_edit_buffer::text_insert(std::string &text, std::size_t &caret,
                                   std::size_t &anchor,
                                   std::string_view inserted,
                                   std::size_t max_length,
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

bool text_edit_buffer::erase_selected_text(std::string &text,
                                           std::size_t &caret,
                                           std::size_t &anchor) {
    if (caret == anchor) {
        return false;
    }

    const widget_detail::text_selection span =
        widget_detail::selection_span(caret, anchor);

    text.erase(span.begin, span.end - span.begin);
    caret = span.begin;
    anchor = span.begin;

    return true;
}

bool text_edit_buffer::erase_previous_codepoint(std::string &text,
                                                widget_state &state) {
    if (state.caret == 0) {
        return false;
    }

    const std::size_t begin = core::utf8_previous(text, state.caret);

    text.erase(begin, state.caret - begin);
    state.caret = begin;
    state.anchor = begin;

    return true;
}

bool text_edit_buffer::erase_next_codepoint(std::string &text,
                                            std::size_t &caret) {
    if (caret >= text.size()) {
        return false;
    }

    const std::size_t end = core::utf8_next(text, caret);

    text.erase(caret, end - caret);

    return true;
}

bool text_edit_buffer::copy_selection(std::string_view text, std::size_t caret,
                                      std::size_t anchor) {
    if (caret == anchor) {
        return false;
    }

    const widget_detail::text_selection span =
        widget_detail::selection_span(caret, anchor);

    const std::string copied(text.substr(span.begin, span.end - span.begin));

    SDL_SetClipboardText(copied.c_str());

    return true;
}

std::optional<std::string> text_edit_buffer::clipboard_text() {
    const auto release = [](char *value) { SDL_free(value); };

    const std::unique_ptr<char, decltype(release)> clipboard(
        SDL_GetClipboardText(), release);

    if (clipboard == nullptr) {
        return std::nullopt;
    }

    return std::string(clipboard.get());
}

void text_edit_buffer::select_all(std::string_view text, widget_state &state) {
    state.anchor = 0;
    state.caret = text.size();
}

bool text_edit_buffer::erase_backward(std::string &text, widget_state &state) {
    if (erase_selected_text(text, state.caret, state.anchor)) {
        return true;
    }

    return erase_previous_codepoint(text, state);
}

bool text_edit_buffer::erase_forward(std::string &text, widget_state &state) {
    if (erase_selected_text(text, state.caret, state.anchor)) {
        return true;
    }

    return erase_next_codepoint(text, state.caret);
}

float text_edit_buffer::caret_opacity(widget_state &state, bool focused,
                                      bool selecting, bool restart) {
    const float period = 1.0F;
    const float fade_speed = 5.0F;
    const float tau = 2.0F * std::numbers::pi_v<float>;

    if (!focused) {
        state.caret_focused = false;
        state.caret_phase = 0.0F;

        impl_->owner->approach(state.caret_opacity,
                               {.target = 0.0F, .speed = fade_speed});

        return state.caret_opacity;
    }

    if (!state.caret_focused) {
        state.caret_phase = 0.0F;
    }

    state.caret_focused = true;

    if (selecting || restart) {
        state.caret_phase = 0.0F;
        state.caret_opacity = 1.0F;
        return 1.0F;
    }

    state.caret_phase =
        std::fmod(state.caret_phase + impl_->owner->metrics().dt(), period);

    const float target = 0.5F + (0.5F * std::cos(tau * state.caret_phase));

    state.caret_opacity = target;

    return state.caret_opacity;
}

bool text_edit_buffer::caret_restart() const {
    return impl_->owner->keys().caret_restart();
}
} // namespace manotete::engine::ui
