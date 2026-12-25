#include <cstddef>
#include <cstdint>
#include <format>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_ops.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t item_search_cooldown_ms = 5000;

/// The tick the player's next search waits for, read from the peer or the
/// computer player that owns the id; an unknown id owes no cooldown.
/// @param peers Borrowed peer list supplied by the caller.
/// @param bots Borrowed computer player list supplied by the caller.
/// @param player_id The peer or computer player that would search.
/// @return The tick a search may run again from.
std::uint64_t search_ready_ticks(const std::vector<server_peer> &peers,
                                 const std::vector<server_bot> &bots,
                                 std::uint32_t player_id) {
    for (const server_peer &peer : peers) {
        if (peer.id == player_id) {
            return peer.item_search_ready_ms;
        }
    }

    for (const server_bot &bot : bots) {
        if (bot.player_id == player_id) {
            return bot.item_search_ready_ms;
        }
    }

    return 0;
}

std::string english_event_text(const item::action_event &event) {
    switch (event.kind) {
    case item::action_kind::Show:
        if (event.item_description.empty()) {
            return std::format("{} showed {}.", event.actor_name,
                               event.item_name);
        }

        return std::format("{} showed {}.\n{}", event.actor_name,
                           event.item_name, event.item_description);

    case item::action_kind::Give:
        if (event.view == item::action_view::Target) {
            return std::format("{} handed {} to you.", event.actor_name,
                               event.item_name);
        }

        return std::format("You handed {} to {}.", event.item_name,
                           event.target_name);

    case item::action_kind::Drop:
        return std::format("You dropped {} here.", event.item_name);

    case item::action_kind::Search:
        if (event.found) {
            return std::format("You found {}.", event.item_name);
        }

        return "You found nothing.";
    }

    return {};
}
} // namespace

bool server_state::item_scene_valid(std::int32_t scene) const {
    const data::map *map_data = server_map();

    return map_data != nullptr && scene >= 0 &&
           static_cast<std::size_t>(scene) < map_data->scenes.size();
}

item::location server_state::item_actor_location(server_peer *peer,
                                                 server_bot *bot) {
    server_role *role =
        peer != nullptr ? role_of_peer(peer->id) : bot_held_role(*bot);

    if (role != nullptr && role->unique) {
        return item::location::at_role(
            {.character_id = role->character_id, .name = role->name});
    }

    if (peer != nullptr) {
        return item::location::at_player({
            .uuid = wire_text(peer->player_uuid),
            .nickname = wire_text(peer->info.nickname),
            .character_name = wire_text(peer->info.character_name),
        });
    }

    return item::location::at_player({
        .uuid = bot->player_uuid,
        .nickname = wire_text(bot->info.nickname),
        .character_name = bot->character_name,
    });
}

std::optional<item_actor>
server_state::item_find_actor(std::uint32_t player_id) {
    item_actor actor;
    actor.id = player_id;

    if (server_peer *peer = peer_find(player_id)) {
        if (!holds_slot(*peer) || !peer->ingame || peer->observer) {
            return std::nullopt;
        }

        actor.peer = peer;
        actor.name = std::string(wire_text(peer->info.character_name));
        actor.nickname = std::string(wire_text(peer->info.nickname));
    } else if (server_bot *bot = bot_find(player_id)) {
        if (!bot_in_room(bot->status)) {
            return std::nullopt;
        }

        actor.bot = bot;
        actor.name = bot->character_name;
        actor.nickname = std::string(wire_text(bot->info.nickname));
    } else {
        return std::nullopt;
    }

    actor.scene =
        actor.peer != nullptr ? actor.peer->info.scene : actor.bot->info.scene;

    actor.where = item_actor_location(actor.peer, actor.bot);
    return actor;
}

bool server_state::item_actor_holds(const item_actor &actor,
                                    const item::definition &entry) {
    if (entry.where.kind == item::location_kind::UniqueRole) {
        const server_role *role = actor.peer != nullptr
                                      ? role_of_peer(actor.peer->id)
                                      : bot_held_role(*actor.bot);

        return role != nullptr && role->unique &&
               item::same_role_identity(entry.where, role->character_id,
                                        role->name);
    }

    if (entry.where.kind != item::location_kind::Player) {
        return false;
    }

    if (actor.bot != nullptr) {
        return entry.where.player_uuid == actor.bot->player_uuid &&
               entry.where.character_name == actor.bot->character_name;
    }

    return actor.where.kind == item::location_kind::Player &&
           item::same_location(entry.where, actor.where);
}

void server_state::item_send_actor_event(const item_actor &actor,
                                         const item::action_event &event) {
    if (actor.peer != nullptr) {
        const message_item_event message = item_event_message(event);
        send(actor.peer->id, msg::ItemEvent, &message, sizeof(message));
        return;
    }

    bot_push_entry(
        *actor.bot, bot_entry_kind::Observed,
        {.speaker = event.actor_name, .text = english_event_text(event)});
}

item::action_event
server_state::item_event_base(const item_actor &actor,
                              const item::definition &entry) {
    item::action_event event;
    event.actor = actor.id;
    event.item = entry.id;
    event.scene = actor.scene;
    event.found = true;
    event.has_image = entry.has_image;
    event.image_hash = entry.image_hash;
    event.image_size = entry.image_size;
    event.item_name = entry.name;
    event.item_description = entry.description;
    event.actor_name = actor.name;
    event.actor_nickname = actor.nickname;
    return event;
}

bool server_state::item_search_ready(std::uint32_t player_id) const {
    return SDL_GetTicks() >= search_ready_ticks(peers(), bots(), player_id);
}

item_error server_state::item_search(item_actor &actor) {
    const std::uint64_t now = SDL_GetTicks();

    std::uint64_t &ready = actor.peer != nullptr
                               ? actor.peer->item_search_ready_ms
                               : actor.bot->item_search_ready_ms;

    if (now < ready) {
        return item_error::None;
    }

    ready = now + item_search_cooldown_ms;

    item::action_event event;
    event.kind = item::action_kind::Search;
    event.view = item::action_view::Actor;
    event.actor = actor.id;
    event.scene = actor.scene;
    event.found = false;
    event.has_image = false;
    event.actor_name = actor.name;
    event.actor_nickname = actor.nickname;

    std::vector<std::size_t> candidates;

    for (std::size_t index = 0; index < item_state().items.size(); ++index) {
        const item::definition &entry = item_state().items.at(index);

        if (entry.where.kind == item::location_kind::Scene &&
            entry.where.scene == actor.scene) {
            candidates.push_back(index);
        }
    }

    if (!candidates.empty()) {
        std::uniform_int_distribution<std::size_t> pick(0,
                                                        candidates.size() - 1);

        item::definition &entry =
            item_state().items.at(candidates.at(pick(item_state().rng)));

        entry.where = std::move(actor.where);
        event.found = true;
        event.item = entry.id;
        event.item_name = entry.name;
        event.item_description = entry.description;
        event.has_image = entry.has_image;
        event.image_hash = entry.image_hash;
        event.image_size = entry.image_size;
    }

    item_send_actor_event(actor, event);
    item_broadcast_committed();
    return item_error::None;
}

item_error server_state::item_show(const item_actor &actor,
                                   const item::definition &entry) {
    item::action_event event = item_event_base(actor, entry);
    event.kind = item::action_kind::Show;
    event.view = item::action_view::Room;

    const message_item_event message = item_event_message(event);

    for (const server_peer &peer : peers()) {
        if (!holds_slot(peer) || !peer.ingame ||
            peer.info.scene != actor.scene) {
            continue;
        }

        send(peer.id, msg::ItemEvent, &message, sizeof(message));
    }

    const std::string bot_text = english_event_text(event);

    for (server_bot &bot : bots()) {
        if (!bot_in_room(bot.status) || bot.info.scene != actor.scene) {
            continue;
        }

        bot_push_entry(bot, bot_entry_kind::Observed,
                       {.speaker = event.actor_name, .text = bot_text});
    }

    return item_error::None;
}

std::optional<item_target>
server_state::item_give_target(const item_give_request &request,
                               std::int32_t scene) {
    if (request.target == 0U || request.target == request.actor) {
        return std::nullopt;
    }

    item_target target;

    if (server_peer *peer = peer_find(request.target);
        peer != nullptr && holds_slot(*peer) && peer->ingame &&
        !peer->observer && peer->info.scene == scene) {
        target.peer = peer;
        target.name = std::string(wire_text(peer->info.character_name));
        target.where = item_actor_location(peer, nullptr);
        return target;
    }

    if (server_bot *bot = bot_find(request.target); bot != nullptr &&
                                                    bot_in_room(bot->status) &&
                                                    bot->info.scene == scene) {
        target.bot = bot;
        target.name = bot->character_name;
        target.where = item_actor_location(nullptr, bot);
        return target;
    }

    if (server_role *role = role_of_virtual(request.target);
        role != nullptr && role->unique && role->holder == 0U &&
        role->info.scene == scene) {
        target.name = role->name;

        target.where = item::location::at_role(
            {.character_id = role->character_id, .name = role->name});

        return target;
    }

    return std::nullopt;
}

item_error server_state::item_give(item_actor &actor, item::definition &entry,
                                   std::uint32_t target_player_id) {
    std::optional<item_target> target = item_give_target(
        {.actor = actor.id, .target = target_player_id}, actor.scene);

    if (!target.has_value()) {
        return item_error::InvalidLocation;
    }

    entry.where = std::move(target->where);

    item::action_event event = item_event_base(actor, entry);
    event.kind = item::action_kind::Give;
    event.view = item::action_view::Actor;
    event.target = target_player_id;
    event.target_name = target->name;

    item_send_actor_event(actor, event);
    event.view = item::action_view::Target;

    if (target->peer != nullptr) {
        const message_item_event message = item_event_message(event);
        send(target->peer->id, msg::ItemEvent, &message, sizeof(message));
    } else if (target->bot != nullptr) {
        bot_push_entry(*target->bot, bot_entry_kind::Observed,
                       {
                           .speaker = event.actor_name,
                           .text = english_event_text(event),
                       });
    }

    item_broadcast_committed();
    return item_error::None;
}

item_error server_state::item_drop(const item_actor &actor,
                                   item::definition &entry) {
    entry.where = item::location::at_scene(actor.scene);

    item::action_event event = item_event_base(actor, entry);
    event.kind = item::action_kind::Drop;
    event.view = item::action_view::Actor;

    item_send_actor_event(actor, event);
    item_broadcast_committed();
    return item_error::None;
}

item_error server_state::item_action(std::uint32_t player_id,
                                     item::action_kind kind,
                                     item::action_request request) {
    std::optional<item_actor> actor = item_find_actor(player_id);

    if (!actor.has_value()) {
        return item_error::NotFound;
    }

    if (!item_scene_valid(actor->scene)) {
        return item_error::InvalidLocation;
    }

    if (kind == item::action_kind::Search) {
        return item_search(*actor);
    }

    item::definition *entry = item_find_definition(request.item);

    if (entry == nullptr) {
        return item_error::NotFound;
    }

    if (!item_actor_holds(*actor, *entry)) {
        return item_error::InvalidLocation;
    }

    switch (kind) {
    case item::action_kind::Show:
        return item_show(*actor, *entry);

    case item::action_kind::Give:
        return item_give(*actor, *entry, request.target);

    case item::action_kind::Drop:
        return item_drop(*actor, *entry);

    case item::action_kind::Search:
        break;
    }

    return item_error::InvalidLocation;
}
} // namespace manotete::game::net
