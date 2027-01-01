#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_state_accessors.h"

static mano_accept_wait_t mano_progress_reason(const mano_server_peer_t *peer) {
    const mano_accept_progress_t progress = {
        .ready = peer->ready,
        .missing = peer->missing,
        .uploads_complete = peer->uploads_complete,
    };

    return mano_accept_wait_progress_of(&progress);
}

static const mano_server_peer_t *
mano_loading_peer(const mano_server_data_t *data, uint32_t self_id) {
    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (peer->id == self_id || !peer->hello || !peer->entered ||
            peer->ingame) {
            continue;
        }

        if (mano_progress_reason(peer) != MANO_ACCEPT_WAIT_NONE) {
            return peer;
        }
    }

    return NULL;
}

mano_accept_view_t mano_server_accept_view_of(mano_server_state_t *state,
                                              mano_server_peer_t *peer) {
    mano_accept_view_t view = {MANO_ACCEPT_WAIT_NONE, 0U, 0U};

    if (state == NULL || peer == NULL) {
        return view;
    }

    const mano_server_data_t *data = mano_server_state_data(state);
    view.player = peer->id;
    view.missing = peer->missing;

    const mano_accept_wait_t own = mano_progress_reason(peer);

    if (own != MANO_ACCEPT_WAIT_NONE) {
        view.reason = own;
        return view;
    }

    const mano_server_peer_t *blocker = mano_loading_peer(data, peer->id);

    if (blocker != NULL) {
        view.reason = mano_progress_reason(blocker);
        view.player = blocker->id;
        view.missing = blocker->missing;
        return view;
    }

    bool player_known = false;

    if (data->room != NULL) {
        for (size_t index = 0U; index < data->room->players.count; ++index) {
            if (data->room->players.items[index].info.id == peer->id) {
                player_known = true;
                break;
            }
        }
    }

    view.reason = mano_accept_wait_of_voice(
        player_known ? MANO_VOICE_GATE_NONE : MANO_VOICE_GATE_ROLE_UNKNOWN);

    return view;
}

void mano_server_accept_send_wait(mano_server_state_t *state,
                                  mano_server_peer_t *peer) {
    if (state == NULL || peer == NULL) {
        return;
    }

    const mano_accept_view_t view = mano_server_accept_view_of(state, peer);

    if (peer->wait_sent && peer->wait_reason == view.reason &&
        peer->wait_player == view.player &&
        peer->wait_missing == view.missing) {
        return;
    }

    peer->wait_sent = true;
    peer->wait_reason = view.reason;
    peer->wait_player = view.player;
    peer->wait_missing = view.missing;

    mano_message_wait_status_t message;
    memset(&message, 0, sizeof(message));
    message.reason = (uint32_t)view.reason;
    message.player = view.player;
    message.missing = view.missing;

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_WAIT_STATUS,
                                     &message, sizeof(message), true);
}

static void mano_send_cooldown(mano_server_state_t *state,
                               const mano_server_peer_t *peer) {
    const mano_server_data_t *data = mano_server_state_data(state);
    const int32_t scene = peer->info.scene;

    if (scene < 0 || (uint32_t)scene >= MANO_MAX_SCENES) {
        return;
    }

    mano_message_cooldown_t cooldown;
    memset(&cooldown, 0, sizeof(cooldown));
    cooldown.scene = scene;

    const uint64_t now = mano_net_ticks();
    const uint64_t until = data->cooldown_until[scene];

    cooldown.remaining_ms =
        (uint32_t)(until > now ? (until - now < MANO_SERVER_CHAT_COOLDOWN_MS
                                      ? until - now
                                      : MANO_SERVER_CHAT_COOLDOWN_MS)
                               : 0ULL);

    mano_byte_list_t *buffer = mano_server_packet_catalog_buffer(state);

    if (buffer == NULL) {
        return;
    }

    buffer->count = 0U;

    if (mano_protocol_wire_encode_cooldown_batch(&cooldown, 1U, buffer) ==
        MANO_OK) {
        (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_COOLDOWN,
                                         buffer->items, buffer->count, true);
    }
}

static bool mano_accept_ready_peer(mano_server_state_t *state, int32_t spawn,
                                   mano_server_peer_t *peer, uint64_t now) {
    const mano_accept_view_t view = mano_server_accept_view_of(state, peer);
    mano_server_accept_send_wait(state, peer);

    if (view.reason != MANO_ACCEPT_WAIT_NONE) {
        if (now - mano_server_state_data(state)->last_accept_log >=
            MANO_SERVER_ACCEPT_LOG_INTERVAL_MS) {
            mano_server_state_data(state)->last_accept_log = now;
        }

        return false;
    }

    const mano_server_role_t *role = NULL;
    const bool unique = role != NULL && role->unique;
    const int32_t start = unique ? role->info.scene : spawn;

    mano_message_enter_accepted_t message;
    memset(&message, 0, sizeof(message));
    message.scene = start;
    message.player_id = peer->id;

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_ENTER_ACCEPTED,
                                     &message, sizeof(message), true);

    peer->ingame = true;
    peer->info.in_game = 1U;
    peer->info.synced = 1U;
    peer->info.scene = start;
    peer->info.expression = unique ? role->info.expression : 0U;
    peer->info.stand = 0U;

    if (!peer->observer) {
        const char *name = peer->info.character_name[0] != '\0'
                               ? peer->info.character_name
                               : peer->info.nickname;

        mano_bot_observe_join(
            state, name, mano_text_length(name, sizeof(peer->info.nickname)),
            peer->id);
    }

    /* A player entering the middle of a playback joins it at once. */
    mano_server_script_list_send(state, peer->id);
    mano_server_script_send_state(state, peer->id);
    return true;
}

bool mano_server_accept_try(mano_server_state_t *state) {
    if (state == NULL) {
        return false;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const uint64_t now = mano_net_ticks();
    const int32_t spawn = mano_server_spawn_scene(data);
    bool accepted = false;

    for (size_t index = 0U; index < data->peers.count; ++index) {
        mano_server_peer_t *peer = &data->peers.items[index];

        if (!peer->hello || !peer->entered || peer->ingame) {
            continue;
        }

        if (mano_accept_ready_peer(state, spawn, peer, now)) {
            accepted = true;
        }
    }

    if (!accepted) {
        return false;
    }

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (peer->hello && peer->ingame) {
            mano_send_cooldown(state, peer);
        }
    }

    mano_server_broadcast_room(state);
    return true;
}
