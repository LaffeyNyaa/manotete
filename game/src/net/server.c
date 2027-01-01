#include "manotete/game/net/server.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/wire_writer.h"

mano_message_catalog_entry_t
mano_catalog_message(const mano_server_catalog_entry_t *entry,
                     const mano_server_resource_t *resource) {
    mano_message_catalog_entry_t out;
    memset(&out, 0, sizeof(out));
    memcpy(out.hash, entry->hash, sizeof(out.hash));
    out.size = entry->size;
    out.owner = entry->owner;
    out.kind = entry->kind;
    out.available = resource != NULL && resource->available ? 1U : 0U;

    memcpy(out.rel, entry->rel,
           mano_text_length(entry->rel, sizeof(entry->rel)));

    return out;
}

char *mano_presence_name(const mano_message_player_t *info) {
    if (info == NULL) {
        return NULL;
    }

    const char *source =
        info->character_name[0] != '\0' ? info->character_name : info->nickname;

    return mano_net_str_dup(source,
                            mano_text_length(source, sizeof(info->nickname)));
}

uint8_t mano_online_flag(bool enabled, bool online) {
    return enabled && online ? 1U : 0U;
}

bool mano_script_snapshot_rel_valid(const char *rel, size_t rel_size) {
    if (rel == NULL || rel_size == 0U) {
        return false;
    }

    const char prefix[] = "room-scripts/snapshots/";
    const size_t prefix_size = sizeof(prefix) - 1U;

    if (rel_size <= prefix_size || memcmp(rel, prefix, prefix_size) != 0) {
        return false;
    }

    const char *tail = rel + prefix_size;
    const size_t tail_size = rel_size - prefix_size;

    if (tail_size < 5U || memcmp(tail + tail_size - 4U, ".zip", 4U) != 0) {
        return false;
    }

    for (size_t index = 0U; index < tail_size - 4U; ++index) {
        if (tail[index] == '/' || tail[index] == '\\') {
            return false;
        }
    }

    return true;
}

mano_join_admission_t mano_admit_member(bool already_joined, uint32_t members,
                                        uint32_t capacity) {
    if (already_joined) {
        return MANO_JOIN_ADMISSION_ALREADY_MEMBER;
    }

    return members < capacity ? MANO_JOIN_ADMISSION_JOINED
                              : MANO_JOIN_ADMISSION_FULL;
}

uint32_t mano_member_slots(const mano_server_peer_list_t *peers,
                           size_t bot_count) {
    uint32_t count = 0U;

    if (peers != NULL) {
        for (size_t index = 0U; index < peers->count; ++index) {
            if (mano_holds_slot(&peers->items[index])) {
                ++count;
            }
        }
    }

    return count + (uint32_t)bot_count;
}

bool mano_upload_budget_fits(size_t used, size_t bytes) {
    return bytes <= MANO_SERVER_UPLOAD_BUDGET_BYTES &&
           used <= MANO_SERVER_UPLOAD_BUDGET_BYTES - bytes;
}

bool mano_transfer_recent_match(const mano_server_sent_transfer_t *sent,
                                const uint8_t hash[MANO_HASH_SIZE],
                                uint64_t now) {
    if (sent == NULL || hash == NULL) {
        return false;
    }

    return mano_net_hash_equal(sent->hash, hash) == MANO_OK &&
           now >= sent->ticks && now - sent->ticks < MANO_SERVER_NEED_GRACE_MS;
}

bool mano_holds_slot(const mano_server_peer_t *peer) {
    return peer != NULL && peer->hello &&
           (peer->disconnect_at == 0ULL ||
            peer->disconnect_at > mano_net_ticks());
}

void mano_server_reject_peer(mano_server_state_t *state, uint32_t peer_id,
                             const char *reason_key, size_t reason_size) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || peer->net_peer == NULL) {
        return;
    }

    mano_message_reject_t reject;
    memset(&reject, 0, sizeof(reject));

    mano_wire_writer_t *writer =
        mano_wire_writer_create(reject.reason, sizeof(reject.reason));

    if (writer != NULL) {
        mano_wire_writer_copy(writer, reason_key, reason_size);
        mano_wire_writer_destroy(writer);
    }

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_REJECT, &reject,
                                     sizeof(reject), true);

    peer->disconnect_at = mano_net_ticks() + MANO_SERVER_KICK_DELAY_MS;
}

void mano_server_broadcast_room(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || !data->room_open) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    if (data->last_broadcast != 0ULL &&
        now - data->last_broadcast < MANO_SERVER_ROOM_BROADCAST_INTERVAL_MS) {
        return;
    }

    data->last_broadcast = now;

    mano_message_room_state_t snapshot;
    mano_server_build_room_state(data, &snapshot);

    memcpy(snapshot.room_name, data->room_name,
           mano_text_length(data->room_name, sizeof(snapshot.room_name)));

    memcpy(snapshot.map_id, data->map_id,
           mano_text_length(data->map_id, sizeof(snapshot.map_id)));

    memcpy(snapshot.map_name, data->map_name,
           mano_text_length(data->map_name, sizeof(snapshot.map_name)));

    snapshot.capacity = data->capacity;
    snapshot.voice_synthesis = data->voice_synthesis ? 1U : 0U;
    snapshot.voice_translation = data->voice_translation ? 1U : 0U;
    snapshot.voice_online = data->voice_online ? 1U : 0U;
    snapshot.mt_online = data->mt_online ? 1U : 0U;
    snapshot.voice_fish = data->voice_fish ? 1U : 0U;
    snapshot.voice_tone = data->voice_tone ? 1U : 0U;

    mano_byte_list_t *buffer = mano_server_packet_room_buffer(state);

    if (buffer == NULL) {
        return;
    }

    buffer->count = 0U;

    if (mano_protocol_wire_encode_room_state(&snapshot, buffer) == MANO_OK) {
        (void)mano_server_state_send(state, 0U, MANO_MSG_ROOM_STATE,
                                     buffer->items, buffer->count, false);
    }
}
