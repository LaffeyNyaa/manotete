#include "manotete/game/ui/play_history_view.h"

#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
struct play_history_view::impl {
    history_layout_view history_layout;
    std::uint32_t history_voice_utterance = 0;
    fade history{.current = 0.0F, .target = 0.0F, .speed = 5.0F};
    bool history_open = false;
};

play_history_view::play_history_view() : impl_(std::make_unique<impl>()) {}

play_history_view::~play_history_view() = default;

history_layout_view &play_history_view::history_layout() {
    return impl_->history_layout;
}

const history_layout_view &play_history_view::history_layout() const {
    return impl_->history_layout;
}

std::uint32_t &play_history_view::history_voice_utterance() {
    return impl_->history_voice_utterance;
}

const std::uint32_t &play_history_view::history_voice_utterance() const {
    return impl_->history_voice_utterance;
}

fade &play_history_view::history() { return impl_->history; }

const fade &play_history_view::history() const { return impl_->history; }

bool &play_history_view::history_open() { return impl_->history_open; }

const bool &play_history_view::history_open() const {
    return impl_->history_open;
}

void play_history_view::hide() { history_open() = false; }
} // namespace manotete::game::ui
