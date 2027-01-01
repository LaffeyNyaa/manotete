#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/bot_item_outcome.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_bots_status.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

#define MANO_ITEM_SEARCH_COOLDOWN_MS 5000ULL

typedef struct item_actor {
    uint32_t id;
    int32_t scene;
    bool bot;
    mano_server_peer_t *peer;
    mano_server_bot_t *server_bot;
    char name[MANO_NET_NAME_CAPACITY];
    char nickname[MANO_NET_NAME_CAPACITY];
    mano_item_location_t where;
} item_actor_t;

static void actor_destroy(item_actor_t *actor) {
    if (actor != NULL) {
        mano_item_location_destroy(&actor->where);
    }
}

static bool scene_valid(const mano_server_data_t *data, int32_t scene) {
    return data != NULL && data->room != NULL && scene >= 0 &&
           (size_t)scene < data->room->map.scenes.count;
}

static mano_status_t build_actor_location(mano_server_data_t *data,
                                          item_actor_t *actor) {
    if (actor->peer != NULL) {
        mano_server_role_t *role = NULL;

        if (actor->peer->info.character_id[0] != '\0') {
            role = mano_server_role_by_id(
                data, actor->peer->info.character_id,
                mano_text_length(actor->peer->info.character_id,
                                 sizeof(actor->peer->info.character_id)));

            if (role == NULL || !role->unique ||
                role->holder != actor->peer->id) {
                role = NULL;
            }
        }

        if (role != NULL) {
            const mano_item_role_key_t key = {
                .character_id = role->character_id,
                .character_id_size = strlen(role->character_id),
                .name = role->name,
                .name_size = mano_text_length(role->name, sizeof(role->name))};

            if (mano_item_location_at_role(&actor->where, &key) == MANO_OK) {
                return MANO_OK;
            }

            return MANO_ERR_INVALID;
        }

        const mano_item_player_key_t key = {
            .uuid = actor->peer->player_uuid,
            .uuid_size = mano_text_length(actor->peer->player_uuid,
                                          sizeof(actor->peer->player_uuid)),
            .nickname = actor->peer->info.nickname,
            .nickname_size = mano_text_length(
                actor->peer->info.nickname, sizeof(actor->peer->info.nickname)),
            .character_name = actor->peer->info.character_name,
            .character_name_size =
                mano_text_length(actor->peer->info.character_name,
                                 sizeof(actor->peer->info.character_name))};

        if (mano_item_location_at_player(&actor->where, &key) == MANO_OK) {
            return MANO_OK;
        }

        return MANO_ERR_INVALID;
    }

    mano_server_bot_t *bot = actor->server_bot;

    if (bot == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_server_role_t *role = NULL;
    const mano_server_data_t *const_data = data;

    if (const_data != NULL && bot->has_role_index &&
        bot->role_index < const_data->roles.count) {
        mano_server_role_t *candidate =
            &((mano_server_data_t *)data)->roles.items[bot->role_index];

        if (candidate->unique && candidate->holder == bot->player_id) {
            role = candidate;
        }
    }

    if (role != NULL) {
        const mano_item_role_key_t key = {
            .character_id = role->character_id,
            .character_id_size = strlen(role->character_id),
            .name = role->name,
            .name_size = mano_text_length(role->name, sizeof(role->name))};

        if (mano_item_location_at_role(&actor->where, &key) == MANO_OK) {
            return MANO_OK;
        }

        return MANO_ERR_INVALID;
    }

    const mano_item_player_key_t key = {
        .uuid = bot->player_uuid != NULL ? bot->player_uuid : "",
        .uuid_size = bot->player_uuid != NULL ? strlen(bot->player_uuid) : 0U,
        .nickname = bot->info.nickname,
        .nickname_size =
            mano_text_length(bot->info.nickname, sizeof(bot->info.nickname)),
        .character_name =
            bot->character_name != NULL ? bot->character_name : "",
        .character_name_size =
            bot->character_name != NULL ? strlen(bot->character_name) : 0U};

    if (mano_item_location_at_player(&actor->where, &key) == MANO_OK) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

static bool find_actor(mano_server_state_t *state, item_actor_t *actor,
                       uint32_t player_id) {
    mano_server_data_t *data = mano_server_state_data(state);
    memset(actor, 0, sizeof(*actor));
    actor->id = player_id;

    mano_server_peer_t *peer = mano_server_peer_by_id(data, player_id);

    if (peer != NULL) {
        if (!mano_holds_slot(peer) || !peer->ingame || peer->observer) {
            return false;
        }

        actor->peer = peer;
        actor->scene = peer->info.scene;

        memcpy(actor->name,
               peer->info.character_name[0] != '\0' ? peer->info.character_name
                                                    : peer->info.nickname,
               sizeof(actor->name) - 1U);

        memcpy(actor->nickname, peer->info.nickname,
               sizeof(actor->nickname) - 1U);

        return build_actor_location(data, actor) == MANO_OK;
    }

    mano_server_bots_t *controller =
        data != NULL ? (mano_server_bots_t *)data->bots : NULL;

    mano_server_bot_t *bot = controller != NULL
                                 ? mano_server_bots_by_id(controller, player_id)
                                 : NULL;

    if (bot == NULL || !mano_bot_in_room(bot->status)) {
        return false;
    }

    actor->bot = true;
    actor->server_bot = bot;
    actor->scene = bot->info.scene;

    memcpy(actor->name, bot->character_name != NULL ? bot->character_name : "",
           sizeof(actor->name) - 1U);

    memcpy(actor->nickname, bot->info.nickname, sizeof(actor->nickname) - 1U);
    return build_actor_location(data, actor) == MANO_OK;
}

static uint64_t *ready_ticks_of(mano_server_state_t *state,
                                uint32_t player_id) {
    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, player_id);

    if (peer != NULL) {
        return &peer->item_search_ready_ms;
    }

    mano_server_bots_t *controller =
        data != NULL ? (mano_server_bots_t *)data->bots : NULL;

    mano_server_bot_t *bot = controller != NULL
                                 ? mano_server_bots_by_id(controller, player_id)
                                 : NULL;

    return bot != NULL ? &bot->item_search_ready_ms : NULL;
}

bool mano_server_item_search_ready(const mano_server_state_t *state,
                                   uint32_t player_id) {
    if (state == NULL) {
        return false;
    }

    uint64_t *ready = ready_ticks_of((mano_server_state_t *)state, player_id);
    return ready == NULL || mano_net_ticks() >= *ready;
}

static bool actor_holds(const item_actor_t *actor,
                        const mano_item_definition_t *entry) {
    if (entry->where.kind == MANO_ITEM_LOCATION_UNIQUE_ROLE) {
        if (actor->peer != NULL) {
            const char *id = actor->peer->info.character_id;

            return entry->where.character_id != NULL &&
                   strcmp(entry->where.character_id, id) == 0;
        }

        return false;
    }

    if (entry->where.kind != MANO_ITEM_LOCATION_PLAYER) {
        return false;
    }

    return mano_item_same_player_identity(
        &entry->where,
        actor->peer != NULL ? actor->peer->player_uuid
                            : actor->where.player_uuid,
        actor->peer != NULL ? mano_text_length(actor->peer->player_uuid,
                                               sizeof(actor->peer->player_uuid))
                            : (actor->where.player_uuid != NULL
                                   ? strlen(actor->where.player_uuid)
                                   : 0U),
        actor->nickname, strlen(actor->nickname), actor->name,
        strlen(actor->name));
}

static const char *event_text(const mano_item_action_event_t *event,
                              char *buffer, size_t capacity) {
    const char *name = event->item_name != NULL ? event->item_name : "";
    const char *actor = event->actor_name != NULL ? event->actor_name : "";

    switch (event->kind) {
    case MANO_ITEM_ACTION_SHOW:
        if (event->item_description == NULL ||
            event->item_description[0] == '\0') {
            (void)snprintf(buffer, capacity, "%s showed %s.", actor, name);
        } else {
            (void)snprintf(buffer, capacity, "%s showed %s.\n%s", actor, name,
                           event->item_description);
        }

        return buffer;

    case MANO_ITEM_ACTION_GIVE:
        if (event->view == MANO_ITEM_ACTION_VIEW_TARGET) {
            (void)snprintf(buffer, capacity, "%s handed %s to you.", actor,
                           name);
        } else {
            (void)snprintf(buffer, capacity, "You handed %s to %s.", name,
                           event->target_name != NULL ? event->target_name
                                                      : "");
        }

        return buffer;

    case MANO_ITEM_ACTION_DROP:
        (void)snprintf(buffer, capacity, "You dropped %s here.", name);
        return buffer;

    case MANO_ITEM_ACTION_SEARCH:
        if (event->found) {
            (void)snprintf(buffer, capacity, "You found %s.", name);
        } else {
            (void)snprintf(buffer, capacity, "You found nothing.");
        }

        return buffer;
    }

    return "";
}

static void fill_event(item_actor_t *actor, const mano_item_definition_t *entry,
                       mano_item_action_event_t *event) {
    memset(event, 0, sizeof(*event));
    event->actor = actor->id;
    event->scene = actor->scene;
    event->found = true;

    if (entry != NULL) {
        event->item = entry->id;
        event->has_image = entry->has_image;
        event->image_size = entry->image_size;

        memcpy(event->image_hash.bytes, entry->image_hash.bytes,
               MANO_HASH_SIZE);

        event->item_name = entry->name;
        event->item_description = entry->description;
    }

    event->actor_name = actor->name;
    event->actor_nickname = actor->nickname;
}

static void send_actor_event(mano_server_state_t *state, item_actor_t *actor,
                             const mano_item_action_event_t *event) {
    if (actor->peer != NULL && actor->peer->net_peer != NULL) {
        const mano_message_item_event_t message =
            mano_item_event_message(event);

        (void)mano_server_packet_enqueue(actor->peer->net_peer,
                                         MANO_MSG_ITEM_EVENT, &message,
                                         sizeof(message), true);

        return;
    }

    char text[MANO_BOT_ENTRY_CAPACITY];
    event_text(event, text, sizeof(text));

    mano_server_bot_push_entry(state, actor->server_bot,
                               MANO_BOT_ENTRY_KIND_OBSERVED, actor->name,
                               strlen(actor->name), text, strlen(text));
}

static void observe_bots_scene(mano_server_state_t *state, int32_t scene,
                               const char *speaker,
                               const mano_item_action_event_t *event) {
    mano_server_data_t *data = mano_server_state_data(state);

    mano_server_bots_t *controller =
        data != NULL ? (mano_server_bots_t *)data->bots : NULL;

    if (controller == NULL) {
        return;
    }

    mano_server_bot_list_t *bots = mano_server_bots_list(controller);
    char text[MANO_BOT_ENTRY_CAPACITY];
    event_text(event, text, sizeof(text));

    for (size_t index = 0U; index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (mano_bot_in_room(bot->status) && bot->info.scene == scene) {
            mano_server_bot_push_entry(state, bot, MANO_BOT_ENTRY_KIND_OBSERVED,
                                       speaker != NULL ? speaker : "",
                                       speaker != NULL ? strlen(speaker) : 0U,
                                       text, strlen(text));
        }
    }
}

static void broadcast_event_state(mano_server_state_t *state,
                                  const mano_item_action_event_t *event) {
    const mano_message_item_event_t message = mano_item_event_message(event);

    (void)mano_server_state_send(state, 0U, MANO_MSG_ITEM_EVENT, &message,
                                 sizeof(message), true);
}

static uint32_t pick_floor(mano_server_data_t *data,
                           const mano_uint32_list_t *ids) {
    if (ids->count == 0U) {
        return 0U;
    }

    data->rng_state =
        data->rng_state != 0ULL ? data->rng_state : 0x9E3779B97F4A7C15ULL;

    data->rng_state ^= data->rng_state << 13U;
    data->rng_state ^= data->rng_state >> 7U;
    data->rng_state ^= data->rng_state << 17U;
    return ids->items[data->rng_state % ids->count];
}

static mano_item_error_t run_search(mano_server_state_t *state,
                                    item_actor_t *actor) {
    mano_server_data_t *data = mano_server_state_data(state);
    uint64_t *ready = ready_ticks_of(state, actor->id);
    const uint64_t now = mano_net_ticks();

    if (ready != NULL && now < *ready) {
        return MANO_ITEM_ERROR_PENDING;
    }

    if (ready != NULL) {
        *ready = now + MANO_ITEM_SEARCH_COOLDOWN_MS;
    }

    mano_uint32_list_t floors =
        mano_bot_item_floor_ids(&data->items, actor->scene);

    const uint32_t picked_id = pick_floor(data, &floors);
    free(floors.items);

    mano_item_action_event_t event;
    fill_event(actor, NULL, &event);
    event.kind = MANO_ITEM_ACTION_SEARCH;
    event.view = MANO_ITEM_ACTION_VIEW_ACTOR;
    event.found = picked_id != 0U;

    if (picked_id != 0U) {
        mano_item_definition_t *entry = NULL;

        for (size_t index = 0U; index < data->items.count; ++index) {
            if (data->items.items[index].id == picked_id) {
                entry = &data->items.items[index];
                break;
            }
        }

        if (entry != NULL) {
            mano_item_location_destroy(&entry->where);
            entry->where = actor->where;
            memset(&actor->where, 0, sizeof(actor->where));
            fill_event(actor, entry, &event);
            event.kind = MANO_ITEM_ACTION_SEARCH;
            event.found = true;
            ++data->item_generation;
        }
    }

    send_actor_event(state, actor, &event);
    return MANO_ITEM_ERROR_NONE;
}

static mano_item_error_t run_show(mano_server_state_t *state,
                                  item_actor_t *actor,
                                  const mano_item_definition_t *entry) {
    mano_item_action_event_t event;
    fill_event(actor, entry, &event);
    event.kind = MANO_ITEM_ACTION_SHOW;
    event.view = MANO_ITEM_ACTION_VIEW_ROOM;

    const mano_message_item_event_t message = mano_item_event_message(&event);
    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (mano_holds_slot(peer) && peer->ingame && !peer->observer &&
            peer->info.scene == actor->scene && peer->net_peer != NULL) {
            (void)mano_server_packet_enqueue(peer->net_peer,
                                             MANO_MSG_ITEM_EVENT, &message,
                                             sizeof(message), true);
        }
    }

    observe_bots_scene(state, actor->scene, actor->name, &event);
    return MANO_ITEM_ERROR_NONE;
}

static mano_status_t resolve_target(mano_server_state_t *state,
                                    item_actor_t *actor, uint32_t target_id,
                                    mano_item_location_t *where, char *name,
                                    size_t capacity) {
    mano_server_data_t *data = mano_server_state_data(state);

    if (target_id == 0U || target_id == actor->id) {
        return MANO_ERR_INVALID;
    }

    mano_server_peer_t *peer = mano_server_peer_by_id(data, target_id);

    if (peer != NULL) {
        if (!mano_holds_slot(peer) || !peer->ingame || peer->observer ||
            peer->info.scene != actor->scene) {
            return MANO_ERR_INVALID;
        }

        item_actor_t target;
        memset(&target, 0, sizeof(target));
        target.id = target_id;
        target.peer = peer;

        if (build_actor_location(data, &target) != MANO_OK) {
            actor_destroy(&target);
            return MANO_ERR_INVALID;
        }

        *where = target.where;
        memset(&target.where, 0, sizeof(target.where));

        const char *label = peer->info.character_name[0] != '\0'
                                ? peer->info.character_name
                                : peer->info.nickname;

        memcpy(name, label, mano_text_length(label, capacity - 1U));
        return MANO_OK;
    }

    mano_server_bots_t *controller =
        data != NULL ? (mano_server_bots_t *)data->bots : NULL;

    mano_server_bot_t *bot = controller != NULL
                                 ? mano_server_bots_by_id(controller, target_id)
                                 : NULL;

    if (bot != NULL) {
        if (!mano_bot_in_room(bot->status) || bot->info.scene != actor->scene) {
            return MANO_ERR_INVALID;
        }

        item_actor_t target;
        memset(&target, 0, sizeof(target));
        target.id = target_id;
        target.bot = true;
        target.server_bot = bot;

        if (build_actor_location(data, &target) != MANO_OK) {
            actor_destroy(&target);
            return MANO_ERR_INVALID;
        }

        *where = target.where;
        memset(&target.where, 0, sizeof(target.where));

        const char *label =
            bot->character_name != NULL ? bot->character_name : "";

        memcpy(name, label, mano_text_length(label, capacity - 1U));
        return MANO_OK;
    }

    for (size_t index = 0U; index < data->roles.count; ++index) {
        mano_server_role_t *role = &data->roles.items[index];

        if (role->virtual_id == target_id && role->unique &&
            role->holder == 0U && role->info.scene == actor->scene) {
            const mano_item_role_key_t key = {
                .character_id = role->character_id,
                .character_id_size = strlen(role->character_id),
                .name = role->name,
                .name_size = mano_text_length(role->name, sizeof(role->name))};

            if (mano_item_location_at_role(where, &key) != MANO_OK) {
                return MANO_ERR_INVALID;
            }

            memcpy(name, role->name,
                   mano_text_length(role->name, capacity - 1U));

            return MANO_OK;
        }
    }

    return MANO_ERR_INVALID;
}

static mano_item_error_t run_give(mano_server_state_t *state,
                                  item_actor_t *actor,
                                  mano_item_definition_t *entry,
                                  uint32_t target_id) {
    mano_item_location_t where;
    char target_name[MANO_NET_NAME_CAPACITY] = {0};

    if (resolve_target(state, actor, target_id, &where, target_name,
                       sizeof(target_name)) != MANO_OK) {
        return MANO_ITEM_ERROR_INVALIDLOCATION;
    }

    mano_item_location_destroy(&entry->where);
    entry->where = where;
    ++mano_server_state_data(state)->item_generation;

    mano_item_action_event_t event;
    fill_event(actor, entry, &event);
    event.kind = MANO_ITEM_ACTION_GIVE;
    event.view = MANO_ITEM_ACTION_VIEW_ACTOR;
    event.target = target_id;

    send_actor_event(state, actor, &event);
    event.target_name = target_name;
    event.view = MANO_ITEM_ACTION_VIEW_TARGET;

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *target_peer = mano_server_peer_by_id(data, target_id);

    if (target_peer != NULL && target_peer->net_peer != NULL) {
        const mano_message_item_event_t message =
            mano_item_event_message(&event);

        (void)mano_server_packet_enqueue(target_peer->net_peer,
                                         MANO_MSG_ITEM_EVENT, &message,
                                         sizeof(message), true);
    } else if (target_peer == NULL) {
        mano_server_bots_t *controller =
            data->bots != NULL ? (mano_server_bots_t *)data->bots : NULL;

        mano_server_bot_t *target_bot =
            controller != NULL ? mano_server_bots_by_id(controller, target_id)
                               : NULL;

        if (target_bot != NULL) {
            char text[MANO_BOT_ENTRY_CAPACITY];
            event_text(&event, text, sizeof(text));

            mano_server_bot_push_entry(
                state, target_bot, MANO_BOT_ENTRY_KIND_OBSERVED, actor->name,
                strlen(actor->name), text, strlen(text));
        }
    }

    broadcast_event_state(state, &event);
    return MANO_ITEM_ERROR_NONE;
}

static mano_item_error_t run_drop(mano_server_state_t *state,
                                  item_actor_t *actor,
                                  mano_item_definition_t *entry) {
    mano_item_location_t where;

    if (mano_item_location_at_scene(&where, actor->scene) != MANO_OK) {
        return MANO_ITEM_ERROR_INVALIDLOCATION;
    }

    mano_item_location_destroy(&entry->where);
    entry->where = where;
    ++mano_server_state_data(state)->item_generation;

    mano_item_action_event_t event;
    fill_event(actor, entry, &event);
    event.kind = MANO_ITEM_ACTION_DROP;
    event.view = MANO_ITEM_ACTION_VIEW_ACTOR;

    send_actor_event(state, actor, &event);
    broadcast_event_state(state, &event);
    return MANO_ITEM_ERROR_NONE;
}

mano_item_error_t mano_server_item_action(mano_server_state_t *state,
                                          uint32_t player_id,
                                          mano_item_action_kind_t kind,
                                          mano_item_action_request_t request) {
    if (state == NULL) {
        return MANO_ITEM_ERROR_NOTFOUND;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return MANO_ITEM_ERROR_NOTFOUND;
    }

    item_actor_t actor;

    if (!find_actor(state, &actor, player_id)) {
        return MANO_ITEM_ERROR_NOTFOUND;
    }

    if (!scene_valid(data, actor.scene)) {
        actor_destroy(&actor);
        return MANO_ITEM_ERROR_INVALIDLOCATION;
    }

    if (kind == MANO_ITEM_ACTION_SEARCH) {
        const mano_item_error_t error = run_search(state, &actor);
        actor_destroy(&actor);
        return error;
    }

    mano_item_definition_t *entry = NULL;

    for (size_t index = 0U; index < data->items.count; ++index) {
        if (data->items.items[index].id == request.item) {
            entry = &data->items.items[index];
            break;
        }
    }

    if (entry == NULL) {
        actor_destroy(&actor);
        return MANO_ITEM_ERROR_NOTFOUND;
    }

    if (!actor_holds(&actor, entry)) {
        actor_destroy(&actor);
        return MANO_ITEM_ERROR_INVALIDLOCATION;
    }

    mano_item_error_t error = MANO_ITEM_ERROR_INVALIDLOCATION;

    switch (kind) {
    case MANO_ITEM_ACTION_SHOW:
        error = run_show(state, &actor, entry);
        break;

    case MANO_ITEM_ACTION_GIVE:
        error = run_give(state, &actor, entry, request.target);
        break;

    case MANO_ITEM_ACTION_DROP:
        error = run_drop(state, &actor, entry);
        break;

    case MANO_ITEM_ACTION_SEARCH:
        break;
    }

    actor_destroy(&actor);
    return error;
}

void mano_server_handle_item_action(
    mano_server_state_t *state, uint32_t peer_id,
    const mano_message_item_action_request_t *request) {
    if (state == NULL || request == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || !peer->ingame || peer->observer ||
        request->action > (uint8_t)MANO_ITEM_ACTION_SEARCH) {
        return;
    }

    const mano_item_error_t error = mano_server_item_action(
        state, peer_id, (mano_item_action_kind_t)request->action,
        (mano_item_action_request_t){request->item, request->target});

    if (error == MANO_ITEM_ERROR_PENDING) {
        return;
    }

    if (error != MANO_ITEM_ERROR_NONE) {
        return;
    }
}
