#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_ops.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t item_sync_timeout_ms = 15000;

std::string item_scene_key(const item::player_key &who) {
    std::string key;

    auto append = [&key](std::string_view part) {
        key += std::to_string(part.size());
        key.push_back(':');
        key += part;
    };

    append(who.uuid);
    append(who.nickname);
    append(who.character_name);
    return key;
}

bool contains_peer_id(const std::vector<std::uint32_t> &ids, std::uint32_t id) {
    return std::ranges::find(ids, id) != ids.end();
}

/// True when an admin-supplied player location names the person or computer
/// player identified by these fields. Another peer's persistent UUID never
/// reaches this client — the roster carries none — so a location built there
/// leaves it empty and the nickname with the character name decide instead.
/// @param where Location an admin asked for.
/// @param who The candidate's identity key.
/// @return True when the location names that candidate.
bool item_identity_matches(const item::location &where,
                           const item::player_key &who) {
    if (!where.player_uuid.empty() && where.player_uuid != who.uuid) {
        return false;
    }

    return !who.nickname.empty() && where.nickname == who.nickname &&
           where.character_name == who.character_name;
}

bool all_zero_hash(const std::array<std::uint8_t, item::hash_size> &hash) {
    return std::ranges::all_of(hash,
                               [](std::uint8_t byte) { return byte == 0U; });
}

/// True when the first twelve bytes the catalog holds open as a WebP image.
/// @param header The bytes read from the start of the resource.
/// @return True for a RIFF container carrying the WEBP form type.
bool webp_header(const std::array<char, 12> &header) {
    const std::string_view bytes(header.data(), header.size());
    return bytes.starts_with("RIFF") && bytes.substr(8).starts_with("WEBP");
}
} // namespace

std::vector<std::uint8_t>
server_state::item_encode_list(const std::vector<item::definition> &source,
                               std::uint32_t generation, bool pending) {
    std::vector<message_item_record> records;
    records.reserve(source.size());

    std::ranges::transform(source, std::back_inserter(records),
                           [](const item::definition &entry) {
                               return item_record_message(entry);
                           });

    message_item_list header{};
    header.generation = generation;
    header.pending = pending ? 1U : 0U;

    std::vector<std::uint8_t> packet;
    protocol_wire::encode_item_list(header, records, packet);
    return packet;
}

void server_state::item_send_list(std::uint32_t peer_id, bool pending) {
    server_item_state &state = item_state();
    const bool draft = pending && state.pending_active;

    if (draft) {
        const std::vector<std::uint8_t> packet = item_encode_list(
            state.pending_items, state.pending_generation, true);

        send(peer_id, msg::ItemList, packet.data(), packet.size());
        return;
    }

    // The committed rows change far less often than a client asks for them, so
    // the encoded packet is kept until the generation moves: a flood of tiny
    // requests then reuses it instead of re-encoding the whole list each time.
    if (!state.committed_packet_valid ||
        state.committed_packet_generation != state.generation) {
        state.committed_packet =
            item_encode_list(state.items, state.generation, false);

        state.committed_packet_generation = state.generation;
        state.committed_packet_valid = true;
    }

    send(peer_id, msg::ItemList, state.committed_packet.data(),
         state.committed_packet.size());
}

void server_state::item_broadcast_committed() {
    server_item_state &state = item_state();

    // The rows changed, so whatever was cached no longer describes them; the
    // fresh encode below also primes the cache for the next list request.
    state.committed_packet =
        item_encode_list(state.items, state.generation, false);

    state.committed_packet_generation = state.generation;
    state.committed_packet_valid = true;

    for (const server_peer &peer : peers()) {
        if (!holds_slot(peer) || !peer.joined) {
            continue;
        }

        send(peer.id, msg::ItemList, state.committed_packet.data(),
             state.committed_packet.size());
    }
}

void server_state::item_broadcast_pending() {
    const server_item_state &state = item_state();

    if (!state.pending_active) {
        return;
    }

    const std::vector<std::uint8_t> packet =
        item_encode_list(state.pending_items, state.pending_generation, true);

    for (const server_peer &peer : peers()) {
        if (!holds_slot(peer) || !peer.joined) {
            continue;
        }

        send(peer.id, msg::ItemPending, packet.data(), packet.size());
    }
}

void server_state::item_reply_result(std::uint32_t peer_id,
                                     item_admin_action action,
                                     item_error reason,
                                     std::uint32_t item_id) const {
    message_item_result result{};
    result.ok = reason == item_error::None ? 1U : 0U;
    result.action = static_cast<std::uint8_t>(action);
    result.reason = static_cast<std::uint8_t>(reason);
    result.item_id = item_id;
    send(peer_id, msg::ItemResult, &result, sizeof(result));
}

item_error
server_state::item_validate_image(const item::definition &candidate) const {
    if (candidate.image_size == 0U ||
        candidate.image_size > item::item_image_limit ||
        all_zero_hash(candidate.image_hash)) {
        return item_error::InvalidImage;
    }

    const std::string rel = item::image_rel(candidate.image_hash);
    const server_catalog_entry *entry = catalog_find(0, rel);

    if (entry == nullptr ||
        entry->kind != static_cast<std::uint8_t>(resource_kind::ItemImage) ||
        entry->size != candidate.image_size ||
        entry->hash != candidate.image_hash) {
        return item_error::InvalidImage;
    }

    const std::array<std::uint8_t, item::hash_size> hash = candidate.image_hash;

    const server_resource *resource =
        resource_find(std::as_bytes(std::span(hash)));

    if (resource == nullptr || !resource->available || resource->path.empty()) {
        return item_error::InvalidImage;
    }

    std::array<char, 12> header{};

    if (!engine::platform::file::file_io::read_range(
            resource->path, 0, header.data(), header.size()) ||
        !webp_header(header)) {
        return item_error::InvalidImage;
    }

    return item_error::None;
}

item_error
server_state::item_validate_scene_location(std::int32_t scene) const {
    return item_scene_valid(scene) ? item_error::None
                                   : item_error::InvalidLocation;
}

item_error server_state::item_validate_role_location(item::location &where) {
    server_role *role = role_find(where.character_id);

    if (role == nullptr || !role->unique ||
        where.character_id != role->character_id ||
        where.character_name != role->name) {
        return item_error::InvalidLocation;
    }

    where = item::location::at_role(
        {.character_id = role->character_id, .name = role->name});

    return item_error::None;
}

bool server_state::item_match_peer_location(item::location &where) {
    for (server_peer &peer : peers()) {
        if (!holds_slot(peer) || !peer.joined || peer.observer) {
            continue;
        }

        const item::player_key who{
            .uuid = wire_text(peer.player_uuid),
            .nickname = wire_text(peer.info.nickname),
            .character_name = wire_text(peer.info.character_name),
        };

        if (!item_identity_matches(where, who)) {
            continue;
        }

        server_role *role = role_of_peer(peer.id);

        if (role != nullptr && role->unique) {
            where = item::location::at_role(
                {.character_id = role->character_id, .name = role->name});

            return true;
        }

        where = item::location::at_player(who);
        return true;
    }

    return false;
}

bool server_state::item_match_bot_location(item::location &where) {
    for (server_bot &bot : bots()) {
        if (!bot_in_room(bot.status) || bot.player_uuid.empty()) {
            continue;
        }

        std::string_view nickname = wire_text(bot.info.nickname);

        if (nickname.empty()) {
            nickname = bot.character_name;
        }

        const item::player_key who{
            .uuid = bot.player_uuid,
            .nickname = nickname,
            .character_name = bot.character_name,
        };

        if (!item_identity_matches(where, who)) {
            continue;
        }

        server_role *role = bot_held_role(bot);

        if (role != nullptr && role->unique) {
            where = item::location::at_role(
                {.character_id = role->character_id, .name = role->name});

            return true;
        }

        where = item::location::at_player(who);
        return true;
    }

    return false;
}

item_error
server_state::item_validate_player_location(item::location &where,
                                            const item::definition *original) {
    if (original != nullptr &&
        original->where.kind == item::location_kind::Player &&
        item::same_location(where, original->where)) {
        return item_error::None;
    }

    if (item_match_peer_location(where) || item_match_bot_location(where)) {
        return item_error::None;
    }

    return item_error::InvalidLocation;
}

item_error
server_state::item_validate_location(item::location &where,
                                     const item::definition *original) {
    switch (where.kind) {
    case item::location_kind::Scene:
        return item_validate_scene_location(where.scene);

    case item::location_kind::UniqueRole:
        return item_validate_role_location(where);

    case item::location_kind::Player:
        return item_validate_player_location(where, original);
    }

    return item_error::InvalidLocation;
}

item_error
server_state::item_validate_definition(item::definition &candidate,
                                       const item::definition *original) {
    candidate.name = std::string(engine::core::trim_ascii(candidate.name));

    if (candidate.name.empty() ||
        candidate.name.size() > item::item_name_capacity) {
        return item_error::InvalidName;
    }

    if (candidate.description.size() > item::item_description_capacity) {
        return item_error::InvalidName;
    }

    const item_error location_error =
        item_validate_location(candidate.where, original);

    if (location_error != item_error::None) {
        return location_error;
    }

    if (candidate.has_image) {
        return item_validate_image(candidate);
    }

    candidate.image_hash.fill(0);
    candidate.image_size = 0;
    return item_error::None;
}

const item::definition *
server_state::item_find_definition(std::uint32_t id) const {
    const server_item_state &state = item_state();

    const auto found =
        std::ranges::find_if(state.items, [id](const item::definition &entry) {
            return entry.id == id;
        });

    return found == state.items.end() ? nullptr : &*found;
}

item::definition *server_state::item_find_definition(std::uint32_t id) {
    server_item_state &state = item_state();

    const auto found =
        std::ranges::find_if(state.items, [id](const item::definition &entry) {
            return entry.id == id;
        });

    return found == state.items.end() ? nullptr : &*found;
}

item_error server_state::item_submit(server_peer &peer,
                                     item_admin_action action,
                                     const item::definition &candidate) {
    if (!holds_slot(peer) || !peer.admin) {
        return item_error::NotAdmin;
    }

    server_item_state &state = item_state();

    if (state.pending_active) {
        return item_error::Pending;
    }

    item::definition built = candidate;
    const item::definition *original = nullptr;

    if (action == item_admin_action::Update) {
        original = item_find_definition(built.id);

        if (original == nullptr) {
            return item_error::NotFound;
        }
    } else if (action == item_admin_action::Create) {
        if (state.items.size() >= item::max_items) {
            return item_error::Capacity;
        }

        built.id = state.next_id++;

        if (built.id == 0U) {
            built.id = state.next_id++;
        }
    } else {
        return item_error::InvalidLocation;
    }

    const item_error validation = item_validate_definition(built, original);

    if (validation != item_error::None) {
        return validation;
    }

    state.pending_active = true;
    state.pending_action = action;
    state.pending_item_id = built.id;
    state.pending_items = state.items;

    if (action == item_admin_action::Create) {
        state.pending_items.push_back(std::move(built));
    } else {
        const auto found = std::ranges::find_if(
            state.pending_items, [&built](const item::definition &entry) {
                return entry.id == built.id;
            });

        if (found == state.pending_items.end()) {
            state.pending_active = false;
            state.pending_items.clear();
            return item_error::NotFound;
        }

        *found = std::move(built);
    }

    state.pending_generation = state.generation + 1U;

    if (state.pending_generation == 0U) {
        state.pending_generation = 1U;
    }

    state.pending_ticks = SDL_GetTicks();
    state.pending_admin = peer.id;
    state.pending_confirmed.clear();
    item_broadcast_pending();
    item_check_commit();
    return item_error::None;
}

bool server_state::item_commit_ready() const {
    const server_item_state &state = item_state();

    return std::ranges::all_of(peers(), [&state](const server_peer &peer) {
        if (!holds_slot(peer) || !peer.joined) {
            return true;
        }

        return contains_peer_id(state.pending_confirmed, peer.id);
    });
}

void server_state::item_commit_pending() {
    server_item_state &state = item_state();

    if (!state.pending_active) {
        return;
    }

    const item_admin_action action = state.pending_action;
    const std::uint32_t item_id = state.pending_item_id;
    const std::uint32_t admin = state.pending_admin;

    state.items = std::move(state.pending_items);
    state.pending_items.clear();
    state.generation = state.pending_generation;
    state.pending_active = false;
    state.pending_confirmed.clear();
    state.pending_admin = 0;
    state.pending_action = item_admin_action::Create;
    state.pending_item_id = 0;
    state.pending_generation = 0;
    state.pending_ticks = 0;

    item_broadcast_committed();

    if (admin != 0U && peer_find(admin) != nullptr) {
        item_reply_result(admin, action, item_error::None, item_id);
    }
}

void server_state::item_check_commit() {
    if (!item_state().pending_active) {
        return;
    }

    if (!item_commit_ready()) {
        return;
    }

    item_commit_pending();
}

void server_state::item_update(std::uint64_t now) {
    const server_item_state &state = item_state();

    if (!state.pending_active ||
        now - state.pending_ticks < item_sync_timeout_ms) {
        return;
    }

    item_commit_pending();
}

void server_state::item_list_for_join(server_peer &peer) {
    if (!holds_slot(peer) || !peer.joined) {
        return;
    }

    item_send_list(peer.id, item_state().pending_active);
}

void server_state::item_remember_scene(const server_peer &peer) {
    if (peer.observer || peer.info.scene < 0) {
        return;
    }

    const data::map *map_data = server_map();

    if (map_data == nullptr ||
        static_cast<std::size_t>(peer.info.scene) >= map_data->scenes.size()) {
        return;
    }

    const std::string_view uuid = wire_text(peer.player_uuid);

    if (uuid.empty()) {
        return;
    }

    item_state().last_scenes.insert_or_assign(
        item_scene_key({
            .uuid = uuid,
            .nickname = wire_text(peer.info.nickname),
            .character_name = wire_text(peer.info.character_name),
        }),
        peer.info.scene);
}

std::int32_t server_state::item_reconnect_scene(const server_peer &peer,
                                                std::int32_t fallback) const {
    if (peer.observer) {
        return fallback;
    }

    const std::string_view uuid = wire_text(peer.player_uuid);

    if (uuid.empty()) {
        return fallback;
    }

    const std::string key = item_scene_key({
        .uuid = uuid,
        .nickname = wire_text(peer.info.nickname),
        .character_name = wire_text(peer.info.character_name),
    });

    const auto found = item_state().last_scenes.find(key);

    if (found == item_state().last_scenes.end()) {
        return fallback;
    }

    const data::map *map_data = server_map();

    if (map_data == nullptr || found->second < 0 ||
        static_cast<std::size_t>(found->second) >= map_data->scenes.size()) {
        return fallback;
    }

    return found->second;
}

void server_state::item_peer_left(std::uint32_t peer_id) {
    server_item_state &state = item_state();
    std::erase(state.pending_confirmed, peer_id);

    if (state.pending_admin == peer_id) {
        state.pending_admin = 0;
    }

    item_check_commit();
}

void server_state::item_bot_removed(const server_bot &bot) {
    if (bot.player_uuid.empty()) {
        return;
    }

    std::int32_t scene = bot.info.scene;
    const data::map *map_data = server_map();

    if (map_data == nullptr || scene < 0 ||
        static_cast<std::size_t>(scene) >= map_data->scenes.size()) {
        scene = spawn_scene();
    }

    auto matches_bot = [&bot](const item::definition &entry) {
        return entry.where.kind == item::location_kind::Player &&
               entry.where.player_uuid == bot.player_uuid &&
               entry.where.character_name == bot.character_name;
    };

    bool changed = false;

    for (item::definition &entry : item_state().items) {
        if (!matches_bot(entry)) {
            continue;
        }

        entry.where = item::location::at_scene(scene);
        changed = true;
    }

    bool pending_changed = false;

    if (item_state().pending_active) {
        for (item::definition &entry : item_state().pending_items) {
            if (matches_bot(entry)) {
                entry.where = item::location::at_scene(scene);
                pending_changed = true;
            }
        }
    }

    if (changed) {
        item_broadcast_committed();
    }

    if (pending_changed) {
        item_broadcast_pending();
    }
}

void server_state::handle_item_list_request(server_peer &peer) {
    if (!holds_slot(peer) || !peer.joined) {
        return;
    }

    // One tiny request would otherwise rebuild and encode the whole item list
    // per message; turning a peer's flood into the same cadence every other
    // room-wide command uses bounds the amplification.
    if (!peer.state_change_due(SDL_GetTicks())) {
        return;
    }

    item_send_list(peer.id, false);
}

void server_state::handle_item_create(server_peer &peer,
                                      const message_item_record &record) {
    if (!holds_slot(peer) || !peer.admin) {
        item_reply_result(peer.id, item_admin_action::Create,
                          item_error::NotAdmin, record.id);

        return;
    }

    if (item_state().pending_active) {
        item_reply_result(peer.id, item_admin_action::Create,
                          item_error::Pending, record.id);

        return;
    }

    if (!item_record_valid(record)) {
        const item_error reason =
            record.location_kind >
                    static_cast<std::uint8_t>(item::location_kind::Player)
                ? item_error::InvalidLocation
                : item_error::InvalidImage;

        item_reply_result(peer.id, item_admin_action::Create, reason,
                          record.id);

        return;
    }

    const item_error error = item_submit(peer, item_admin_action::Create,
                                         item_definition_from(record));

    if (error != item_error::None) {
        item_reply_result(peer.id, item_admin_action::Create, error, record.id);
    }
}

void server_state::handle_item_update(server_peer &peer,
                                      const message_item_record &record) {
    if (!holds_slot(peer) || !peer.admin) {
        item_reply_result(peer.id, item_admin_action::Update,
                          item_error::NotAdmin, record.id);

        return;
    }

    if (item_state().pending_active) {
        item_reply_result(peer.id, item_admin_action::Update,
                          item_error::Pending, record.id);

        return;
    }

    if (!item_record_valid(record)) {
        const item_error reason =
            record.location_kind >
                    static_cast<std::uint8_t>(item::location_kind::Player)
                ? item_error::InvalidLocation
                : item_error::InvalidImage;

        item_reply_result(peer.id, item_admin_action::Update, reason,
                          record.id);

        return;
    }

    const item_error error = item_submit(peer, item_admin_action::Update,
                                         item_definition_from(record));

    if (error != item_error::None) {
        item_reply_result(peer.id, item_admin_action::Update, error, record.id);
    }
}

void server_state::handle_item_delete(server_peer &peer,
                                      const message_item_delete &remove) {
    if (!holds_slot(peer) || !peer.admin) {
        item_reply_result(peer.id, item_admin_action::Delete,
                          item_error::NotAdmin, remove.id);

        return;
    }

    server_item_state &state = item_state();

    if (state.pending_active) {
        item_reply_result(peer.id, item_admin_action::Delete,
                          item_error::Pending, remove.id);

        return;
    }

    if (item_find_definition(remove.id) == nullptr) {
        item_reply_result(peer.id, item_admin_action::Delete,
                          item_error::NotFound, remove.id);

        return;
    }

    std::erase_if(state.items, [id = remove.id](const item::definition &entry) {
        return entry.id == id;
    });

    ++state.generation;

    if (state.generation == 0U) {
        state.generation = 1U;
    }

    const message_item_delete notice{.id = remove.id};

    for (const server_peer &other : peers()) {
        if (!holds_slot(other) || !other.joined) {
            continue;
        }

        send(other.id, msg::ItemDelete, &notice, sizeof(notice));
    }

    item_broadcast_committed();

    item_reply_result(peer.id, item_admin_action::Delete, item_error::None,
                      remove.id);
}

void server_state::handle_item_action(
    server_peer &peer, const message_item_action_request &request) {
    if (!holds_slot(peer) || !peer.ingame || peer.observer) {
        item_reply_result(peer.id, item_admin_action::Action,
                          item_error::NotFound, request.item);

        return;
    }

    if (!item_action_request_valid(request)) {
        item_reply_result(peer.id, item_admin_action::Action,
                          item_error::InvalidLocation, request.item);

        return;
    }

    const item_error error =
        item_action(peer.id, static_cast<item::action_kind>(request.action),
                    {.item = request.item, .target = request.target});

    item_reply_result(peer.id, item_admin_action::Action, error, request.item);
}

void server_state::handle_item_sync_confirm(
    server_peer &peer, const message_item_sync_confirm &confirm) {
    if (!holds_slot(peer) || !peer.joined) {
        return;
    }

    server_item_state &state = item_state();

    if (!state.pending_active ||
        confirm.generation != state.pending_generation) {
        return;
    }

    if (!contains_peer_id(state.pending_confirmed, peer.id)) {
        state.pending_confirmed.push_back(peer.id);
    }

    item_check_commit();
}
} // namespace manotete::game::net
