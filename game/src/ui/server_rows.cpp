#include "manotete/game/ui/server_rows.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/room_count.h"

namespace manotete::game::ui::detail {
namespace {
std::string unknown_value() {
    return std::string(engine::i18n::tr(engine::i18n::key::serverValueUnknown));
}

std::string players_text(const net::server_probe_status &status) {
    if (status.reach != net::server_reach::Online) {
        return unknown_value();
    }

    return format_room_count(status.players, status.capacity);
}

std::string latency_text(const net::server_probe_status &status) {
    switch (status.reach) {
    case net::server_reach::Online:
        return engine::i18n::format(engine::i18n::key::pingValue,
                                    static_cast<int>(status.latency_ms));

    case net::server_reach::Incompatible:
        return std::string(
            engine::i18n::tr(status.protocol_mismatch
                                 ? engine::i18n::key::netVersionMismatch
                                 : engine::i18n::key::netGameVersionMismatch));

    default:
        return unknown_value();
    }
}

/// The probe status is a plain aggregate without an equality of its own, so
/// the cache compares the fields it reads.
/// @param left Left edge in logical pixels.
/// @param right Right edge in logical pixels.
/// @return True when same probe holds; false otherwise.
bool same_probe(const net::server_probe_status &left,
                const net::server_probe_status &right) {
    return left.reach == right.reach && left.name == right.name &&
           left.players == right.players && left.capacity == right.capacity &&
           left.latency_ms == right.latency_ms &&
           left.protocol_mismatch == right.protocol_mismatch;
}
} // namespace

server_rows &server_rows::instance() {
    static server_rows rows;
    return rows;
}

std::string server_rows::entry_label(const core::game &game, std::size_t index,
                                     const net::server_probe_status &status) {
    if (!status.name.empty()) {
        return status.name;
    }

    return net::server_default_name(game, index);
}

server_row_labels server_rows::labels(core::game &game, std::size_t index,
                                      const core::lobby_server &entry) {
    row &slot = slot_for(game, index, entry);

    return {
        .name = slot.name,
        .address = entry.address,
        .players = slot.players,
        .latency = slot.latency,
    };
}

const std::vector<std::size_t> &server_rows::order(core::game &game) {
    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    rows.resize(servers.size());

    bool changed = sort_order.size() != servers.size();

    for (std::size_t index = 0; index < servers.size(); ++index) {
        const net::server_probe_status &status =
            probe(game, servers.at(index).address);

        row &slot = rows.at(index);

        if (slot.ordered_reach != status.reach ||
            slot.ordered_latency_ms != status.latency_ms) {
            changed = true;
        }

        slot.ordered_reach = status.reach;
        slot.ordered_latency_ms = status.latency_ms;
    }

    if (changed) {
        sort_order = net::server_display_order(game);
    }

    return sort_order;
}

bool server_rows::incompatible(std::size_t index) const {
    return rows.at(index).probe.reach == net::server_reach::Incompatible;
}

const net::server_probe_status &server_rows::probe(const core::game &game,
                                                   std::string_view address) {
    if (game.server_browser() == nullptr) {
        static const net::server_probe_status unknown;
        return unknown;
    }

    return game.server_browser()->status(address);
}

server_rows::row &server_rows::slot_for(core::game &game, std::size_t index,
                                        const core::lobby_server &entry) {
    rows.resize(game.settings().lobby_servers.size());

    row &slot = rows.at(index);
    const net::server_probe_status &status = probe(game, entry.address);
    const std::string_view code = engine::i18n::locale::language();

    if (!same_probe(slot.probe, status) || slot.entry_name != entry.name ||
        slot.entry_address != entry.address || slot.language != code) {
        slot.probe = status;
        slot.entry_name = entry.name;
        slot.entry_address = entry.address;
        slot.language = std::string(code);
        slot.name = entry_label(game, index, status);
        slot.players = players_text(status);
        slot.latency = latency_text(status);
    }

    return slot;
}
} // namespace manotete::game::ui::detail
