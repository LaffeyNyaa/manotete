#include "manotete/game/net/server_browser.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/network/host.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_address.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t probe_connect_timeout_ms = 4000;
constexpr std::uint64_t probe_reply_timeout_ms = 3000;
constexpr std::size_t probe_active_limit = 8;
constexpr std::size_t probe_start_limit = 2;

std::uint32_t reach_group(server_reach reach) {
    switch (reach) {
    case server_reach::Online:
        return 0;
    case server_reach::Incompatible:
        return 1;
    default:
        return 2;
    }
}

const server_probe_status &unknown_status() {
    static const server_probe_status status;
    return status;
}

/// One saved server's probe while it is queued, connecting or waiting for its
/// reply. The status outlives a failed probe so its row keeps the last name.
struct probe_record {
    std::string host;
    std::uint16_t port = 0;
    std::unique_ptr<engine::network::host> client;
    std::uint32_t token = 0;
    std::uint32_t peer = 0;
    std::uint64_t started_ticks = 0;
    std::uint64_t sent_ticks = 0;
    bool connected = false;
    bool finished = false;
    server_probe_status status;
};

std::uint32_t next_latency(std::uint64_t now, std::uint64_t sent_ticks) {
    const std::uint64_t elapsed = now >= sent_ticks ? now - sent_ticks : 0;

    return static_cast<std::uint32_t>(std::min<std::uint64_t>(
        elapsed, std::numeric_limits<std::uint32_t>::max()));
}
} // namespace

struct server_browser::impl {
    std::map<std::string, probe_record> probes;

    /// Addresses still waiting for a probe slot; a deque because the queue
    /// only ever pops from the front.
    std::deque<std::string> pending;

    std::vector<std::unique_ptr<engine::network::host>> retired;
    std::uint32_t next_token = 0;

    void retire(probe_record &record);
    bool start(probe_record &record, std::string_view address);
    static void mark_offline(probe_record &record);
    static void poll(probe_record &record, std::uint64_t now);

    static void on_event(probe_record &record, engine::network::event_kind kind,
                         std::uint32_t peer, msg type, std::uint64_t now,
                         const void *data, std::size_t size);

    static void on_reply(probe_record &record, const message_query_reply &reply,
                         std::uint64_t now);

    void update();
    void cancel();
    [[nodiscard]] bool active() const;
};

void server_browser::impl::retire(probe_record &record) {
    if (record.client != nullptr) {
        retired.push_back(std::move(record.client));
    }

    record.connected = false;
    record.peer = 0;
    record.sent_ticks = 0;
}

bool server_browser::impl::start(probe_record &record,
                                 std::string_view address) {
    std::array<char, server_address_capacity> host{};
    std::uint16_t port = 0;

    if (!parse_server_address(address, host.data(), host.size(), port)) {
        mark_offline(record);
        return false;
    }

    record.host = host.data();
    record.port = port;
    record.connected = false;
    record.peer = 0;
    record.sent_ticks = 0;
    record.finished = false;
    record.token = next_token + 1;
    next_token = record.token;

    try {
        record.client = std::make_unique<engine::network::host>();
    } catch (const std::exception &) {
        record.client.reset();
        mark_offline(record);
        return false;
    }

    record.started_ticks = SDL_GetTicks();

    if (!record.client->connect(record.host, record.port)) {
        retire(record);
        mark_offline(record);
        return false;
    }

    return true;
}

void server_browser::impl::mark_offline(probe_record &record) {
    record.status.reach = server_reach::Offline;
    record.status.protocol_mismatch = false;
    record.status.players = 0;
    record.status.capacity = 0;
    record.status.latency_ms = 0;
    record.finished = true;
}

void server_browser::impl::poll(probe_record &record, std::uint64_t now) {
    record.client->poll([&record, now](engine::network::event_kind kind,
                                       std::uint32_t peer, std::uint32_t type,
                                       const void *data, std::size_t size) {
        on_event(record, kind, peer, msg_from_wire(type), now, data, size);
    });
}

void server_browser::impl::on_event(probe_record &record,
                                    engine::network::event_kind kind,
                                    std::uint32_t peer, msg type,
                                    std::uint64_t now, const void *data,
                                    std::size_t size) {
    switch (kind) {
    case engine::network::event_kind::Connected: {
        if (record.finished) {
            break;
        }

        record.connected = true;
        record.peer = peer;
        record.sent_ticks = now;

        message_query query;

        query.token = record.token;

        const bool sent = record.client->send(
            {.peer = peer, .type = static_cast<std::uint32_t>(msg::Query)},
            &query, sizeof(query), 0);

        if (!sent) {
            mark_offline(record);
        }

        break;
    }
    case engine::network::event_kind::ConnectFailed:
    case engine::network::event_kind::Disconnected:
        if (!record.finished) {
            mark_offline(record);
        }

        break;

    case engine::network::event_kind::Receive: {
        if (record.finished || type != msg::QueryReply ||
            size < sizeof(message_query_reply)) {
            break;
        }

        const auto *reply = static_cast<const message_query_reply *>(data);

        if (reply->token != record.token) {
            break;
        }

        on_reply(record, *reply, now);
        break;
    }
    }
}

void server_browser::impl::on_reply(probe_record &record,
                                    const message_query_reply &reply,
                                    std::uint64_t now) {
    record.finished = true;

    if (reply.protocol != protocol_version) {
        record.status.reach = server_reach::Incompatible;
        record.status.protocol_mismatch = true;
        record.status.latency_ms = 0;
        return;
    }

    if (wire_text(reply.game_version) != MANOTETE_PROJECT_VERSION) {
        record.status.reach = server_reach::Incompatible;
        record.status.protocol_mismatch = false;
        record.status.latency_ms = 0;
        return;
    }

    record.status.reach = server_reach::Online;
    record.status.protocol_mismatch = false;
    record.status.players = reply.players;
    record.status.capacity = reply.capacity;
    record.status.name = std::string(wire_text(reply.room_name));
    record.status.latency_ms = next_latency(now, record.sent_ticks);
}

void server_browser::impl::update() {
    retired.clear();

    const std::uint64_t now = SDL_GetTicks();

    for (auto &entry : probes) {
        if (entry.second.client != nullptr) {
            poll(entry.second, now);
        }
    }

    for (auto &entry : probes) {
        probe_record &record = entry.second;

        if (record.client == nullptr) {
            continue;
        }

        if (!record.finished) {
            const bool timed_out =
                record.connected
                    ? now - record.sent_ticks >= probe_reply_timeout_ms
                    : now - record.started_ticks >= probe_connect_timeout_ms;

            if (timed_out) {
                mark_offline(record);
            }
        }

        if (!record.finished) {
            continue;
        }

        if (record.connected) {
            record.client->disconnect(record.peer);
        }

        retire(record);
    }

    auto live = static_cast<std::size_t>(
        std::ranges::count_if(probes, [](const auto &entry) {
            return entry.second.client != nullptr;
        }));

    std::size_t started = 0;

    while (started < probe_start_limit && live < probe_active_limit &&
           !pending.empty()) {
        const std::string address = std::move(pending.front());

        pending.pop_front();
        ++started;

        const auto it = probes.find(address);

        if (it == probes.end() || it->second.client != nullptr) {
            continue;
        }

        if (start(it->second, address)) {
            ++live;
        }
    }
}

void server_browser::impl::cancel() {
    pending.clear();

    for (auto &entry : probes) {
        if (entry.second.client != nullptr) {
            retire(entry.second);
        }
    }
}

bool server_browser::impl::active() const {
    return !pending.empty() ||
           std::ranges::any_of(probes, [](const auto &entry) {
               return entry.second.client != nullptr;
           });
}

server_browser::server_browser() : impl_(std::make_unique<impl>()) {}

server_browser::~server_browser() = default;

void server_browser::refresh(const std::vector<std::string> &addresses) {
    for (auto &entry : impl_->probes) {
        if (entry.second.client != nullptr) {
            impl_->retire(entry.second);
        }
    }

    impl_->pending.clear();

    std::map<std::string, probe_record> next;

    for (const std::string &address : addresses) {
        const std::string canonical = canonical_server_address(address);

        if (canonical.empty() || next.contains(canonical)) {
            continue;
        }

        probe_record record;

        if (const auto it = impl_->probes.find(canonical);
            it != impl_->probes.end()) {
            record.status = it->second.status;
        }

        next.emplace(canonical, std::move(record));
        impl_->pending.push_back(canonical);
    }

    impl_->probes = std::move(next);
}

void server_browser::update() { impl_->update(); }

void server_browser::cancel() { impl_->cancel(); }

bool server_browser::active() const { return impl_->active(); }

const server_probe_status &
server_browser::status(std::string_view address) const {
    const std::string canonical = canonical_server_address(address);

    const std::string key =
        canonical.empty() ? std::string(address) : canonical;

    const auto it = impl_->probes.find(key);

    if (it != impl_->probes.end()) {
        return it->second.status;
    }

    return unknown_status();
}

std::vector<std::size_t>
rank_server_rows(const std::vector<server_rank> &rows) {
    std::vector<std::size_t> order(rows.size());

    std::iota(order.begin(), order.end(), std::size_t{0});

    std::ranges::stable_sort(
        order, [&rows](std::size_t left, std::size_t right) {
            const std::uint32_t left_group = reach_group(rows.at(left).reach);
            const std::uint32_t right_group = reach_group(rows.at(right).reach);

            if (left_group != right_group) {
                return left_group < right_group;
            }

            if (rows.at(left).reach == server_reach::Online &&
                rows.at(right).reach == server_reach::Online &&
                rows.at(left).latency_ms != rows.at(right).latency_ms) {
                return rows.at(left).latency_ms < rows.at(right).latency_ms;
            }

            return false;
        });

    return order;
}

void refresh_saved_servers(core::state &game) {
    std::vector<std::string> addresses;

    addresses.reserve(game.settings.lobby_servers.size());

    std::ranges::transform(
        game.settings.lobby_servers |
            std::views::filter([](const core::lobby_server &entry) {
                return !entry.address.empty();
            }),
        std::back_inserter(addresses),
        [](const core::lobby_server &entry) { return entry.address; });

    if (addresses.empty()) {
        if (game.server_browser != nullptr) {
            game.server_browser->cancel();
        }

        return;
    }

    if (game.server_browser == nullptr) {
        game.server_browser = std::make_unique<server_browser>();
    }

    game.server_browser->refresh(addresses);
}

void stop_server_browser(core::state &game) { game.server_browser.reset(); }

void poll_server_browser(core::state &game) {
    if (game.server_browser == nullptr) {
        if (game.settings.lobby_servers.empty()) {
            return;
        }

        game.server_browser = std::make_unique<server_browser>();
    }

    game.server_browser->update();

    bool learned = false;

    for (core::lobby_server &entry : game.settings.lobby_servers) {
        const server_probe_status status = probe_status(game, entry.address);

        if (status.reach != server_reach::Online || status.name.empty() ||
            status.name == entry.name) {
            continue;
        }

        entry.name = status.name;
        learned = true;
    }

    if (learned) {
        core::save_settings(game);
    }
}

server_probe_status probe_status(const core::state &game,
                                 std::string_view address) {
    if (game.server_browser == nullptr) {
        return {};
    }

    return game.server_browser->status(address);
}

std::vector<std::size_t> server_display_order(const core::state &game) {
    std::vector<server_rank> rows;

    rows.reserve(game.settings.lobby_servers.size());

    for (std::size_t index = 0; index < game.settings.lobby_servers.size();
         ++index) {
        const server_probe_status status =
            probe_status(game, game.settings.lobby_servers.at(index).address);

        rows.push_back({
            .index = index,
            .reach = status.reach,
            .latency_ms = status.latency_ms,
        });
    }

    return rank_server_rows(rows);
}

std::string server_default_name(const core::state &game, std::size_t index) {
    if (index >= game.settings.lobby_servers.size()) {
        return {};
    }

    const core::lobby_server &entry = game.settings.lobby_servers.at(index);

    if (!entry.name.empty()) {
        return entry.name;
    }

    const std::string canonical = canonical_server_address(entry.address);

    return canonical.empty() ? entry.address : canonical;
}

server_edit add_saved_server(core::state &game, std::string_view address) {
    const std::string canonical = canonical_server_address(address);

    if (canonical.empty()) {
        return server_edit::Invalid;
    }

    const bool duplicate = std::ranges::any_of(
        game.settings.lobby_servers,
        [&canonical](const core::lobby_server &entry) {
            return canonical_server_address(entry.address) == canonical;
        });

    if (duplicate) {
        return server_edit::Duplicate;
    }

    if (game.settings.lobby_servers.size() >= max_saved_servers) {
        return server_edit::Full;
    }

    game.settings.lobby_servers.push_back(
        {.address = canonical, .name = std::string()});

    core::save_settings(game);
    return server_edit::Ok;
}

bool remove_saved_server(core::state &game, std::size_t index) {
    if (index >= game.settings.lobby_servers.size()) {
        return false;
    }

    game.settings.lobby_servers.erase(game.settings.lobby_servers.begin() +
                                      static_cast<std::ptrdiff_t>(index));

    core::save_settings(game);
    return true;
}
} // namespace manotete::game::net
