#include "manotete/game/ui/play_bots_view.h"

#include <algorithm>
#include <ranges>
#include <unordered_map>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
namespace key = engine::i18n::key;

struct play_bots_view::impl {
    std::unordered_map<std::uint32_t, bot_window_view> bots_views;
    std::uint32_t bots_selected = 0;
    net::bot_add_reason bots_denial = net::bot_add_reason::None;
    bool bots_add_pending = false;
};

play_bots_view::play_bots_view() : impl_(std::make_unique<impl>()) {}

play_bots_view::~play_bots_view() = default;

std::unordered_map<std::uint32_t, bot_window_view> &
play_bots_view::bots_views() {
    return impl_->bots_views;
}

const std::unordered_map<std::uint32_t, bot_window_view> &
play_bots_view::bots_views() const {
    return impl_->bots_views;
}

std::uint32_t &play_bots_view::bots_selected() { return impl_->bots_selected; }

const std::uint32_t &play_bots_view::bots_selected() const {
    return impl_->bots_selected;
}

net::bot_add_reason &play_bots_view::bots_denial() {
    return impl_->bots_denial;
}

const net::bot_add_reason &play_bots_view::bots_denial() const {
    return impl_->bots_denial;
}

bool &play_bots_view::bots_add_pending() { return impl_->bots_add_pending; }

const bool &play_bots_view::bots_add_pending() const {
    return impl_->bots_add_pending;
}

void play_bots_view::merge_bot_lines(net::session &session_data,
                                     std::uint32_t player_id, bool ready) {
    bot_window_view &view = bots_views()[player_id];

    const std::size_t before = view.entries.size();

    for (const net::bot_log_entry &line : session_data.context().bot_log) {
        if (line.player_id != player_id) {
            continue;
        }

        const auto found = std::ranges::lower_bound(view.entries, line.ordinal,
                                                    std::ranges::less{},
                                                    &bot_view_entry::ordinal);

        if (found != view.entries.end() && found->ordinal == line.ordinal) {
            continue;
        }

        bot_view_entry copy;
        copy.ordinal = line.ordinal;
        copy.kind = line.kind;
        copy.speaker = line.speaker;

        // A heard line reads as one sentence naming its speaker, so the pane
        // needs no name label over the bubble.
        copy.text = line.kind == net::bot_entry_kind::Heard
                        ? engine::i18n::format(key::botsHeardLine, line.speaker,
                                               line.text)
                        : line.text;

        if (ready && view.newest_seen > 0 && line.ordinal > view.newest_seen) {
            view.appear.try_emplace(line.ordinal, 0.0F);
        }

        view.entries.insert(found, std::move(copy));

        if (view.entries.size() > bots_view_limit) {
            view.entries.erase(view.entries.begin());
        }

        ++view.entries_revision;
    }

    // The newest page answered, so the empty-pane latch no longer guards
    // anything.
    if (before == 0 && !view.entries.empty()) {
        view.newest_requested = false;
    }
}

void play_bots_view::advance_entry_ages(float dt) {
    for (auto &pair : bots_views()) {
        bot_window_view &view = pair.second;

        for (auto age = view.appear.begin(); age != view.appear.end();) {
            age->second += dt;

            if (age->second >= bots_appear_seconds) {
                age = view.appear.erase(age);
            } else {
                ++age;
            }
        }
    }
}

void play_bots_view::prune_bot_views(net::session &session_data, bool ready) {
    for (auto view = bots_views().begin(); view != bots_views().end();) {
        const bool present =
            std::ranges::any_of(session_data.context().bots,
                                [id = view->first](const net::bot_info &row) {
                                    return row.player_id == id;
                                });

        if (present) {
            merge_bot_lines(session_data, view->first, ready);
            ++view;
        } else {
            view = bots_views().erase(view);
        }
    }
}

net::bot_info *play_bots_view::select_bot(net::session &session_data) {
    if (std::ranges::none_of(session_data.context().bots,
                             [id = bots_selected()](const net::bot_info &row) {
                                 return row.player_id == id;
                             })) {
        bots_selected() = session_data.context().bots.empty()
                              ? 0
                              : session_data.context().bots.front().player_id;
    }

    const auto found =
        std::ranges::find_if(session_data.context().bots,
                             [id = bots_selected()](const net::bot_info &row) {
                                 return row.player_id == id;
                             });

    if (found == session_data.context().bots.end()) {
        return nullptr;
    }

    return &*found;
}

void play_bots_view::load_newest_page(play::room_driver *driver,
                                      net::bot_info *bot) {
    if (bot == nullptr) {
        return;
    }

    bot_window_view &view = bots_views()[bots_selected()];

    if (view.entries.empty() && !view.newest_requested) {
        view.newest_requested = true;

        if (driver != nullptr) {
            driver->request_bot_history(
                {.player_id = bots_selected(), .ordinal = bots_no_ordinal});
        }
    }

    bot->log_complete =
        !view.entries.empty() && view.entries.front().ordinal == 1;
}
} // namespace manotete::game::ui
