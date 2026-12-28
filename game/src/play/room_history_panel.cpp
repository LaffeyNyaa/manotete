#include "manotete/game/play/room_history_panel.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include "manotete/game/net/protocol.h"

namespace manotete::game::play {
namespace {
constexpr std::size_t history_limit = 500;
} // namespace

void room_history_panel::bump_history_revision(room &target) {
    if (target.next_history_revision == 0) {
        target.next_history_revision = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
    }

    target.history_revision = target.next_history_revision++;
}

bool room_history_panel::append_merged_line(history_line &line,
                                            std::string_view text) {
    if (line.text.size() + text.size() + 1 >= net::chat_capacity) {
        return false;
    }

    line.text += '\n';
    line.text.append(text);
    return true;
}

void room_history_panel::push_history_entry(room &target, history_line entry) {
    if (target.history.size() >= history_limit) {
        target.history.erase(target.history.begin());
    }

    target.history.push_back(std::move(entry));

    room_history_panel::bump_history_revision(target);
}
} // namespace manotete::game::play
