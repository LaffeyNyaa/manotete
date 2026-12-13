#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/server.h"

namespace manotete::game::net {
namespace {
/** The wire view of one room role. */
message_role_entry role_entry_of(const server_role &role) {
    message_role_entry entry{};

    wire_copy(entry.character_id, role.character_id);

    wire_copy(entry.character_name, role.name);

    entry.color.at(0) = role.color.at(0);
    entry.color.at(1) = role.color.at(1);
    entry.color.at(2) = role.color.at(2);

    entry.unique = role.unique ? 1 : 0;
    entry.taken = role.unique && role.holder != 0 ? 1 : 0;
    entry.has_preview = role.has_preview ? 1 : 0;

    if (role.has_preview) {
        std::memcpy(entry.preview.data(), role.preview.data(), hash_size);
    }

    return entry;
}

message_roles roles_payload(const server_state &state) {
    message_roles payload{};

    const std::size_t count = std::min(state.roles.size(), max_roles);
    payload.count = static_cast<std::uint32_t>(count);

    std::ranges::transform(
        state.roles | std::views::take(count), payload.roles.begin(),
        [](const server_role &role) { return role_entry_of(role); });

    return payload;
}

/** The presence a room-owned role keeps in the map. */
message_player presence_of(const server_role &role, std::int32_t scene) {
    message_player player{};
    player.id = role.virtual_id;
    player.resource_owner = 0;
    player.scene = scene;
    player.in_game = 1;
    player.synced = 1;
    player.virtual_role = 1;

    wire_copy(player.character_id, role.character_id);

    wire_copy(player.character_name, role.name);

    player.color.at(0) = role.color.at(0);
    player.color.at(1) = role.color.at(1);
    player.color.at(2) = role.color.at(2);

    return player;
}

void history_send(server_state &state, std::uint32_t peer_id,
                  const server_role &role) {
    if (role.history.empty()) {
        return;
    }

    const std::size_t count =
        std::min(role.history.size(), history_restore_limit);

    const std::size_t offset = role.history.size() - count;

    std::vector<std::uint8_t> buffer(sizeof(message_history) +
                                     (count * sizeof(message_history_line)));

    auto *header = std::bit_cast<message_history *>(
        std::bit_cast<std::uintptr_t>(buffer.data()));

    std::memset(header, 0, sizeof(*header));
    header->count = static_cast<std::uint32_t>(count);

    const std::span<std::uint8_t> body{buffer};

    auto *lines =
        std::bit_cast<message_history_line *>(std::bit_cast<std::uintptr_t>(
            body.subspan(sizeof(message_history)).data()));

    const std::span<message_history_line> line_slots{lines, count};

    for (std::size_t index = 0; index < count; ++index) {
        const server_history_line &source = role.history.at(offset + index);
        message_history_line &target = line_slots.subspan(index, 1).front();

        wire_copy(target.name, source.name);
        wire_copy(target.text, source.text);

        target.color.at(0) = source.color.at(0);
        target.color.at(1) = source.color.at(1);
        target.color.at(2) = source.color.at(2);
        target.bot = source.bot ? 1 : 0;
        target.voiced = source.voiced ? 1 : 0;
        target.preset_voiced = source.preset_voiced ? 1 : 0;
    }

    state.send_bulk(peer_id, msg::RoleHistory, buffer.data(), buffer.size());
}
} // namespace

const data::character *library_character(const core::state &game,
                                         std::string_view id) {
    for (const data::character &candidate : game.data->characters()) {
        if (candidate.id == id) {
            return &candidate;
        }
    }

    return nullptr;
}

std::string character_preview(const core::state &game,
                              const data::character &character_data) {
    if (character_data.expressions.empty()) {
        return {};
    }

    return game.data->path(character_data.expressions.front().sprite);
}

std::uint32_t group_key(const message_player &player) {
    return player.stand != 0 && player.stand != player.id ? player.stand
                                                          : player.id;
}

std::uint32_t group_members(const server_state &state, std::uint32_t key,
                            std::int32_t scene) {
    const auto peers_in_group = std::ranges::count_if(
        state.peers, [key, scene](const server_peer &peer) {
            return holds_slot(peer) && peer.ingame &&
                   peer.info.scene == scene && group_key(peer.info) == key;
        });

    const auto roles_in_group = std::ranges::count_if(
        state.roles, [key, scene](const server_role &role) {
            return role.unique && role.holder == 0 &&
                   role.info.scene == scene && group_key(role.info) == key;
        });

    return static_cast<std::uint32_t>(peers_in_group + roles_in_group);
}

std::int32_t spawn_scene(const server_state &state) {
    const data::map *map_data = server_map(state);

    if (map_data != nullptr && map_data->spawn_scene >= 0 &&
        static_cast<std::size_t>(map_data->spawn_scene) <
            map_data->scenes.size()) {
        return map_data->spawn_scene;
    }

    return 0;
}

void roles_build(server_state &state, const boot_digests &digests) {
    const session &session_data = *state.owner;
    const core::state &game = *session_data.game;
    const core::lobby_state &lobby = game.lobby;

    if (!session_data.host_roles && !lobby.host_roles) {
        return;
    }

    const std::int32_t spawn = spawn_scene(state);

    for (const core::host_role &prepared : lobby.prepared_roles) {
        if (state.roles.size() >= max_roles ||
            role_find(state, prepared.character_id) != nullptr) {
            continue;
        }

        const data::character *source =
            library_character(game, prepared.character_id);

        if (source == nullptr) {
            engine::core::log_error(engine::i18n::key::logRoleMissing,
                                    prepared.character_id.c_str());

            continue;
        }

        server_role role;
        role.character_id = source->id;
        role.name = source->name;
        role.color = source->color;
        role.unique = prepared.unique;

        const std::string path = character_preview(game, *source);

        if (const engine::core::sha256_digest *digest = digests.find(path)) {
            std::memcpy(role.preview.data(), digest->data(), hash_size);
            role.has_preview = true;
        }

        role.virtual_id = virtual_role_id_base +
                          static_cast<std::uint32_t>(state.roles.size());

        role.info = presence_of(role, spawn);
        state.roles.push_back(std::move(role));
    }

    state.host_characters = !state.roles.empty();
}

void roles_send(server_state &state, std::uint32_t peer_id) {
    if (state.roles.empty()) {
        return;
    }

    const message_roles payload = roles_payload(state);
    state.send(peer_id, msg::Roles, &payload, sizeof(payload));
}

void roles_broadcast(server_state &state) {
    if (state.roles.empty()) {
        return;
    }

    const message_roles payload = roles_payload(state);
    state.broadcast(msg::Roles, &payload, sizeof(payload), false);
}

server_role *role_find(server_state &state, std::string_view character_id) {
    for (server_role &role : state.roles) {
        if (role.character_id == character_id) {
            return &role;
        }
    }

    return nullptr;
}

server_role *role_of_peer(server_state &state, std::uint32_t peer_id) {
    for (server_role &role : state.roles) {
        if (role.holder == peer_id) {
            return &role;
        }
    }

    return nullptr;
}

server_role *role_of_virtual(server_state &state, std::uint32_t id) {
    for (server_role &role : state.roles) {
        if (role.virtual_id == id) {
            return &role;
        }
    }

    return nullptr;
}

void roles_hold(server_state &state, server_role &role, server_peer &peer) {
    if (!role.unique) {
        return;
    }

    role.holder = peer.id;

    for (server_peer &other : state.peers) {
        if (other.info.stand == role.virtual_id) {
            other.info.stand = peer.id;
        }
    }

    history_send(state, peer.id, role);
}

void roles_release(server_state &state, server_role &role) {
    if (role.holder == 0) {
        return;
    }

    if (server_peer *peer = peer_find(state, role.holder)) {
        role.info.scene = peer->info.scene;
        role.info.expression = peer->info.expression;
    }

    for (server_peer &other : state.peers) {
        if (other.info.stand == role.holder) {
            other.info.stand = role.virtual_id;
        }
    }

    role.holder = 0;
    role.info.stand = 0;
}

void roles_mirror(server_state &state, const server_peer &peer) {
    server_role *role = role_of_peer(state, peer.id);

    if (role == nullptr || !role->unique) {
        return;
    }

    role->info.scene = peer.info.scene;
    role->info.expression = peer.info.expression;
}

void roles_remember(server_state &state, const server_peer &peer,
                    std::string_view text, bool voiced, bool preset_voiced) {
    if (text.empty()) {
        return;
    }

    server_role *role = role_of_peer(state, peer.id);

    if (role == nullptr || !role->unique) {
        return;
    }

    if (role->history.size() >= server_history_limit) {
        role->history.erase(role->history.begin());
    }

    server_history_line line;
    line.name = std::string(wire_text(peer.info.character_name));
    line.text = text;

    line.color = {
        peer.info.color.at(0),
        peer.info.color.at(1),
        peer.info.color.at(2),
    };

    line.bot = peer.info.bot != 0;
    line.voiced = voiced;
    line.preset_voiced = preset_voiced;
    role->history.push_back(std::move(line));
}

void roles_fill_room(const server_state &state, message_room_state &room) {
    for (const server_role &role : state.roles) {
        if (!role.unique || role.holder != 0 || room.count >= max_players) {
            continue;
        }

        room.players.at(room.count++) = role.info;
    }
}
} // namespace manotete::game::net
