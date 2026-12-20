#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_standing.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
namespace {
/// The wire view of one room role.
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

/// The presence a room-owned role keeps in the map.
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

    std::vector<std::uint8_t> &buffer = state.history_buffer;

    buffer.resize(sizeof(message_history) +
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

std::span<const message_player> standing_room(server_state &state) {
    std::vector<message_player> &room = state.standing_buffer;

    room.clear();
    room.reserve(state.peers.size() + state.roles.size() + state.bots.size());

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.ingame) {
            room.push_back(peer.info);
        }
    }

    for (const server_role &role : state.roles) {
        if (role.unique && role.holder == 0) {
            room.push_back(role.info);
        }
    }

    // A computer player holds its place in a group like any other presence:
    // it counts against the cap so a bot and two people already fill a group,
    // and it never carries a follow pointer, so it only ever anchors one.
    for (const server_bot &bot : state.bots) {
        if (bot_in_room(bot.status)) {
            room.push_back(bot.info);
        }
    }

    return std::span<const message_player>{room};
}

namespace {
/// Hands the group `old_anchor` held over to `adopt`. Only a peer carries a
/// group pointer that can need rewriting: a room-owned presence and a computer
/// player are built standing on their own and only ever anchor a group, never
/// follow one.
void standing_retarget(server_state &state, std::uint32_t departing,
                       std::uint32_t old_anchor, std::uint32_t adopt,
                       std::int32_t scene) {
    auto retarget = [departing, old_anchor, adopt,
                     scene](message_player &info) {
        if (info.id == departing || info.stand != old_anchor ||
            info.scene != scene) {
            return;
        }

        info.stand = play::standing_adopted(info, adopt);
    };

    for (server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.ingame) {
            retarget(peer.info);
        }
    }
}
} // namespace

bool standing_join(server_state &state, server_peer &moving,
                   const message_player &target) {
    [[maybe_unused]] const auto standing_snapshot = standing_room(state);

    std::vector<message_player> &room = state.standing_buffer;

    const std::uint32_t target_anchor = play::standing_anchor(target);

    // A computer player that took over a unique role's presence re-keyed that
    // group onto its own id while it still syncs its character, and the room
    // lists neither the bot nor the displaced presence until it enters. It
    // takes the role's scene on entry, the scene the whole group shares, so
    // standing it into the snapshot keeps the cap counting the body on its
    // way instead of letting a fourth member slip in meanwhile.
    if (const server_bot *bot = bot_find(state, target_anchor);
        bot != nullptr && !bot_in_room(bot->status)) {
        message_player standing{};
        standing.id = bot->player_id;
        standing.scene = moving.info.scene;
        standing.in_game = 1;

        room.push_back(standing);
    }

    const std::uint32_t anchor =
        play::standing_join_anchor(room, moving.info, target, server_max_group);

    if (anchor == 0) {
        return false;
    }

    if (play::standing_anchor(moving.info) == anchor) {
        return true;
    }

    standing_leave(state, moving.info);
    moving.info.stand = anchor;
    return true;
}

void standing_leave(server_state &state, const message_player &departing) {
    const std::uint32_t adopt =
        play::standing_leave_anchor(standing_room(state), departing);

    if (adopt == 0) {
        return;
    }

    standing_retarget(state, departing.id, play::standing_anchor(departing),
                      adopt, departing.scene);
}

std::int32_t spawn_scene(const server_state &state) {
    const data::map *map_data = server_map(state);

    if (map_data != nullptr && map_data->spawn_scene.has_value() &&
        std::cmp_less(*map_data->spawn_scene, map_data->scenes.size()) &&
        *map_data->spawn_scene >= 0) {
        return *map_data->spawn_scene;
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

    // The character's presence leaves the map, so the group standing on it
    // passes to the claiming player: that player enters the room with no group
    // pointer of its own, so it anchors the group it takes over and the
    // members never notice the hand-over beyond the name above the sprite.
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

    // The presence returns to the map exactly where its player stood, so it
    // takes the group over as its anchor and the members stay standing
    // together with the character instead of being released by the player's
    // departure.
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
