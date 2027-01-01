#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_catalog.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_peers.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_standing.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"
#include "manotete/game/net/wire_writer.h"

void mano_server_handle_hello(mano_server_state_t *state, uint32_t peer_id,
                              const mano_message_hello_t *hello) {
    if (state == NULL || hello == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || peer->hello) {
        return;
    }

    if (hello->version != MANO_PROTOCOL_VERSION) {
        mano_server_reject_peer(state, peer_id, "netVersionMismatch", 18U);
        return;
    }

    if (!mano_game_version_matches(
            hello->game_version,
            mano_text_length(hello->game_version, sizeof(hello->game_version)),
            MANO_PROJECT_VERSION, strlen(MANO_PROJECT_VERSION))) {
        mano_server_reject_peer(state, peer_id, "netVersionMismatch", 18U);
        return;
    }

    peer->hello = true;

    memcpy(peer->player_uuid, hello->player_uuid,
           mano_text_length(hello->player_uuid, sizeof(hello->player_uuid)));

    mano_message_welcome_t welcome;
    memset(&welcome, 0, sizeof(welcome));
    welcome.player_id = peer_id;
    welcome.capacity = data->capacity;
    welcome.voice_synthesis = data->voice_synthesis ? 1U : 0U;
    welcome.voice_translation = data->voice_translation ? 1U : 0U;
    welcome.host_characters = data->host_characters ? 1U : 0U;
    welcome.voice_online = data->voice_online ? 1U : 0U;
    welcome.mt_online = data->mt_online ? 1U : 0U;
    welcome.bots_enabled = data->bots_allowed ? 1U : 0U;
    welcome.has_thumbnail = data->has_thumbnail_hash ? 1U : 0U;
    memcpy(welcome.thumbnail, data->thumbnail_hash, sizeof(welcome.thumbnail));

    memcpy(welcome.room_name, data->room_name,
           mano_text_length(data->room_name, sizeof(welcome.room_name)));

    memcpy(welcome.map_id, data->map_id,
           mano_text_length(data->map_id, sizeof(welcome.map_id)));

    memcpy(welcome.map_name, data->map_name,
           mano_text_length(data->map_name, sizeof(welcome.map_name)));

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_WELCOME, &welcome,
                                     sizeof(welcome), true);

    memset(&peer->info, 0, sizeof(peer->info));
    peer->info.id = peer_id;
    peer->info.resource_owner = peer_id;

    memcpy(peer->info.nickname, hello->nickname,
           mano_text_length(hello->nickname, sizeof(peer->info.nickname)));

    mano_server_catalog_send_all(state, peer_id);
    (void)mano_server_accept_try(state);
}

void mano_server_handle_join(mano_server_state_t *state, uint32_t peer_id) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->hello) {
        return;
    }

    const uint32_t members = mano_member_slots(&data->peers, 0U);

    const mano_join_admission_t admission =
        mano_admit_member(peer->joined, members, data->capacity);

    if (admission == MANO_JOIN_ADMISSION_FULL) {
        mano_server_reject_peer(state, peer_id, "netRoomFull", 11U);
        return;
    }

    peer->joined = true;
    (void)mano_server_accept_try(state);
}

void mano_server_handle_enter(mano_server_state_t *state, uint32_t peer_id,
                              const mano_message_claim_t *claim) {
    if (state == NULL || claim == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->hello || !peer->joined || peer->entered) {
        return;
    }

    const size_t id_size =
        mano_text_length(claim->character_id, sizeof(claim->character_id));

    mano_server_role_t *role =
        id_size > 0U
            ? mano_server_role_by_id(data, claim->character_id, id_size)
            : NULL;

    if (role != NULL) {
        if (role->unique && role->holder != 0U && role->holder != peer_id) {
            mano_message_role_denied_t denied;
            memset(&denied, 0, sizeof(denied));

            (void)mano_server_packet_enqueue(peer->net_peer,
                                             MANO_MSG_ROLE_DENIED, &denied,
                                             sizeof(denied), true);

            return;
        }

        role->holder = peer_id;
        peer->info = role->info;
        peer->info.id = peer_id;
        peer->info.resource_owner = peer_id;
    } else {
        memcpy(peer->info.character_id, claim->character_id,
               mano_text_length(claim->character_id,
                                sizeof(peer->info.character_id)));

        memcpy(peer->info.character_name, claim->character_name,
               mano_text_length(claim->character_name,
                                sizeof(peer->info.character_name)));

        memcpy(peer->info.color, claim->color, sizeof(peer->info.color));
        peer->info.id = peer_id;
        peer->info.resource_owner = peer_id;
    }

    peer->entered = true;
    (void)mano_server_accept_try(state);
}

void mano_server_handle_chat(mano_server_state_t *state, uint32_t peer_id,
                             const mano_message_chat_t *chat) {
    if (state == NULL || chat == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->ingame || peer->observer) {
        return;
    }

    const char *text = mano_wire_text(chat->text, sizeof(chat->text), NULL);

    if (mano_net_text_empty(text, MANO_NET_CHAT_CAPACITY)) {
        return;
    }

    if (!mano_server_peer_state_change_due((mano_server_peer_t *)peer,
                                           mano_net_ticks())) {
        return;
    }

    const mano_moderation_result_t review =
        mano_moderation_review_chat(text, strlen(text));

    if (review.blocked) {
        mano_message_chat_rejected_t rejected;
        memset(&rejected, 0, sizeof(rejected));
        rejected.reason = (uint32_t)review.category;

        (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_CHAT_REJECTED,
                                         &rejected, sizeof(rejected), true);

        return;
    }

    const uint64_t now = mano_net_ticks();
    const int32_t scene = peer->info.scene;

    if (scene >= 0 && (uint32_t)scene < MANO_MAX_SCENES) {
        if (data->cooldown_until[scene] > now) {
            mano_message_cooldown_t cooldown;
            memset(&cooldown, 0, sizeof(cooldown));
            cooldown.scene = scene;

            cooldown.remaining_ms =
                (uint32_t)(data->cooldown_until[scene] - now);

            (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_COOLDOWN,
                                             &cooldown, sizeof(cooldown), true);

            return;
        }

        data->cooldown_until[scene] = now + MANO_SERVER_CHAT_COOLDOWN_MS;
    }

    mano_message_chat_t out = *chat;
    out.speaker = peer_id;

    out.utterance = data->voice_synthesis
                        ? mano_server_synthesize(state, peer_id, scene, text,
                                                 strlen(text), chat->tone)
                        : 0U;

    (void)mano_server_state_send(state, 0U, MANO_MSG_CHAT, &out, sizeof(out),
                                 true);

    const char *speaker_name = peer->info.character_name[0] != '\0'
                                   ? peer->info.character_name
                                   : peer->info.nickname;

    const mano_chat_source_t source = {peer_id, scene >= 0, scene};

    mano_bot_hear_chat(
        state, &source, speaker_name,
        mano_text_length(speaker_name, sizeof(peer->info.nickname)), text,
        strlen(text), out.utterance);
}

void mano_server_handle_move(mano_server_state_t *state, uint32_t peer_id,
                             const mano_message_move_t *move) {
    if (state == NULL || move == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->ingame || peer->observer || move->scene < 0) {
        return;
    }

    if (data->room != NULL &&
        (size_t)move->scene >= data->room->map.scenes.count) {
        return;
    }

    /* Movement is a room-wide state change: one peer cannot flood the room. */
    if (!mano_server_peer_state_change_due((mano_server_peer_t *)peer,
                                           mano_net_ticks())) {
        return;
    }

    const int32_t from_scene = peer->info.scene;
    ((mano_server_peer_t *)peer)->info.scene = move->scene;

    (void)mano_server_state_send(state, 0U, MANO_MSG_MOVE, move, sizeof(*move),
                                 true);

    const char *mover_name = peer->info.character_name[0] != '\0'
                                 ? peer->info.character_name
                                 : peer->info.nickname;

    mano_bot_observe_move(
        state, peer_id, mover_name,
        mano_text_length(mover_name, sizeof(peer->info.nickname)), from_scene,
        move->scene);
}

void mano_server_handle_teleport(mano_server_state_t *state, uint32_t peer_id,
                                 const mano_message_teleport_t *teleport) {
    if (state == NULL || teleport == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || !peer->admin || !peer->ingame) {
        return;
    }

    const mano_server_peer_t *target =
        mano_server_peer_by_id(mano_server_state_data(state), teleport->target);

    if (target == NULL || !target->ingame) {
        return;
    }

    mano_message_move_t move;
    move.scene = target->info.scene;
    ((mano_server_peer_t *)target)->info.scene = move.scene;

    (void)mano_server_state_send(state, peer_id, MANO_MSG_MOVE, &move,
                                 sizeof(move), true);
}

void mano_server_handle_stand(mano_server_state_t *state, uint32_t peer_id,
                              const mano_message_stand_t *stand) {
    if (state == NULL || stand == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->ingame || peer->observer) {
        return;
    }

    if (stand->target != 0U) {
        const mano_message_player_t anchor_info =
            mano_server_info_of(data, stand->target);

        if (mano_standing_counts(&anchor_info) != MANO_OK ||
            anchor_info.scene != peer->info.scene) {
            return;
        }

        if (data->room != NULL &&
            mano_standing_group_size(
                data->room->players.items, data->room->players.count,
                mano_standing_anchor(&anchor_info),
                anchor_info.scene) >= MANO_SERVER_MAX_GROUP) {
            return;
        }
    }

    ((mano_server_peer_t *)peer)->info.stand = stand->target;

    (void)mano_server_state_send(state, 0U, MANO_MSG_STAND, stand,
                                 sizeof(*stand), true);
}

void mano_server_handle_expression(
    mano_server_state_t *state, uint32_t peer_id,
    const mano_message_expression_t *expression) {
    if (state == NULL || expression == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || !peer->ingame || peer->observer) {
        return;
    }

    ((mano_server_peer_t *)peer)->info.expression = expression->index;

    (void)mano_server_state_send(state, 0U, MANO_MSG_EXPRESSION, expression,
                                 sizeof(*expression), true);
}
