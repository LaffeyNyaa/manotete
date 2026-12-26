#include "manotete/game/play/room_history_panel.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include "manotete/game/net/protocol.h"

namespace manotete::game::play::detail {
namespace {
/// Memory-only cap on the local history panel: it trims only the oldest
/// lines and is never synced whole, so it may run wider than what the server
/// retains; `history_restore_limit` governs the networked restore count.
constexpr std::size_t history_limit = 500;
} // namespace

/// A room seeds itself from the clock only when no caller carried a revision
/// over, so two unrelated rooms never hand out the same revision.
/// @param target Destination selected by the current layout or request.
void room_history_panel::bump_history_revision(room &target) {
    if (target.next_history_revision == 0) {
        target.next_history_revision = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
    }

    target.history_revision = target.next_history_revision++;
}

/// Appends `text` as a continuation line when the merged body still fits one
/// wire field; false leaves the caller to start a new entry.
/// @param line Zero-based line index.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return True when the operation succeeded; false on refusal or failure.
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
} // namespace manotete::game::play::detail
