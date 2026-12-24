#include "manotete/game/ui/play_notices_view.h"

#include <iterator>
#include <ranges>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
struct play_notices_view::impl {
    std::uint64_t notice_cursor = 0;
    std::vector<play_notice> notices;
};

play_notices_view::play_notices_view() : impl_(std::make_unique<impl>()) {}

play_notices_view::~play_notices_view() = default;

std::uint64_t &play_notices_view::notice_cursor() {
    return impl_->notice_cursor;
}

const std::uint64_t &play_notices_view::notice_cursor() const {
    return impl_->notice_cursor;
}

std::vector<play_notice> &play_notices_view::notices() {
    return impl_->notices;
}

const std::vector<play_notice> &play_notices_view::notices() const {
    return impl_->notices;
}

void play_notices_view::refresh_notices(core::game &game) {
    play::room *room = game.active_play_room();

    if (room == nullptr) {
        return;
    }

    auto pending =
        room->notices | std::views::filter([this](const play::notice &event) {
            return event.generation > notice_cursor();
        });

    std::ranges::transform(pending, std::back_inserter(notices()),
                           [this](const play::notice &event) {
                               notice_cursor() = event.generation;

                               play_notice notice;
                               notice.text = event.text;

                               return notice;
                           });
}
} // namespace manotete::game::ui
