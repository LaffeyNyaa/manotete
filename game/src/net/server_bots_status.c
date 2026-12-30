#include "manotete/game/net/server_bots_status.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/wire_writer.h"

static size_t mano_clip_entry_text(const char *text, size_t size) {
    const size_t limit = MANO_BOT_ENTRY_CAPACITY - 1U;

    if (text == NULL || size <= limit) {
        return size;
    }

    size_t end = 0U;

    while (end < size) {
        const size_t next = mano_utf8_next(text, size, end);

        if (next > limit) {
            break;
        }

        end = next;
    }

    return end;
}

mano_message_bot_state_t mano_bot_state_of(const mano_server_bot_t *bot) {
    mano_message_bot_state_t result;
    memset(&result, 0, sizeof(result));
    result.player_id = bot->player_id;
    result.context_tokens = bot->context_tokens;

    result.cache_permille =
        (uint16_t)(bot->cache_permille > 65535U ? 65535U : bot->cache_permille);

    result.status = bot->status;

    if (bot->character_name != NULL) {
        mano_wire_writer_t *writer = mano_wire_writer_create(
            result.character_name, sizeof(result.character_name));

        if (writer != NULL) {
            mano_wire_writer_copy(writer, bot->character_name,
                                  strlen(bot->character_name));

            mano_wire_writer_destroy(writer);
        }
    }

    return result;
}

mano_bot_presence_list_t
mano_bot_presences(const mano_server_peer_list_t *peers,
                   const mano_server_bot_list_t *bots) {
    mano_bot_presence_list_t result = {0};

    if (peers != NULL) {
        for (size_t index = 0U; index < peers->count; ++index) {
            const mano_server_peer_t *peer = &peers->items[index];

            if (!peer->entered || !peer->ingame || peer->observer ||
                !mano_holds_slot(peer)) {
                continue;
            }

            const size_t character_size = mano_text_length(
                peer->info.character_name, sizeof(peer->info.character_name));

            if (character_size == 0U) {
                continue;
            }

            mano_bot_presence_t presence;
            memset(&presence, 0, sizeof(presence));
            presence.id = peer->id;
            presence.gender = MANO_GENDER_OTHER;
            presence.perceives = true;

            presence.name = mano_net_str_dup(
                peer->info.character_name,
                mano_text_length(peer->info.character_name,
                                 sizeof(peer->info.character_name)));

            presence.has_scene = true;
            presence.scene = peer->info.scene;
            MANO_NET_LIST_PUSH(&result, presence);
        }
    }

    if (bots != NULL) {
        for (size_t index = 0U; index < bots->count; ++index) {
            const mano_server_bot_t *bot = &bots->items[index];

            if (!mano_bot_in_room(bot->status) || bot->character_name == NULL ||
                bot->character_name[0] == '\0') {
                continue;
            }

            mano_bot_presence_t presence;
            memset(&presence, 0, sizeof(presence));
            presence.id = bot->player_id;
            presence.gender = bot->character.gender;
            presence.perceives = true;

            presence.name = mano_net_str_dup(bot->character_name,
                                             strlen(bot->character_name));

            presence.has_scene = true;
            presence.scene = bot->info.scene;
            MANO_NET_LIST_PUSH(&result, presence);
        }
    }

    return result;
}

void mano_server_bot_send_entry(mano_server_state_t *state,
                                const mano_message_bot_entry_t *message) {
    if (state == NULL) {
        return;
    }

    const mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (peer->admin && peer->entered && peer->enet_peer != NULL) {
            (void)mano_server_packet_enqueue(peer->enet_peer,
                                             MANO_MSG_BOT_ENTRY, message,
                                             sizeof(*message), true);
        }
    }
}

void mano_server_bot_announce(mano_server_state_t *state,
                              const mano_server_bot_t *bot) {
    if (state == NULL || bot == NULL) {
        return;
    }

    const mano_message_bot_state_t message = mano_bot_state_of(bot);
    const mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (peer->admin && peer->entered && peer->enet_peer != NULL) {
            (void)mano_server_packet_enqueue(peer->enet_peer,
                                             MANO_MSG_BOT_STATE, &message,
                                             sizeof(message), true);
        }
    }
}

void mano_server_bot_push_entry(mano_server_state_t *state,
                                mano_server_bot_t *bot, uint8_t kind,
                                const char *speaker, size_t speaker_size,
                                const char *text, size_t text_size) {
    if (bot == NULL) {
        return;
    }

    const uint32_t ordinal = bot->next_ordinal++;

    mano_bot_context_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.kind = kind;
    entry.ordinal = ordinal;
    entry.speaker = mano_net_str_dup(speaker, speaker_size);
    entry.text = mano_net_str_dup(text, text_size);
    MANO_NET_LIST_PUSH(&bot->context, entry);

    /* A script playback feeds a line per beat and calls nothing, so nothing
       folds meanwhile and the tail needs its own ceiling. */
    mano_bot_cap_unfolded(bot);

    mano_message_bot_entry_t message;
    memset(&message, 0, sizeof(message));
    message.player_id = bot->player_id;
    message.ordinal = ordinal;
    message.kind = kind;

    mano_wire_writer_t *speaker_writer =
        mano_wire_writer_create(message.speaker, sizeof(message.speaker));

    if (speaker_writer != NULL) {
        mano_wire_writer_copy(speaker_writer, speaker, speaker_size);
        mano_wire_writer_destroy(speaker_writer);
    }

    const size_t clipped = mano_clip_entry_text(text, text_size);

    mano_wire_writer_t *text_writer =
        mano_wire_writer_create(message.text, sizeof(message.text));

    if (text_writer != NULL) {
        mano_wire_writer_copy(text_writer, text, clipped);
        mano_wire_writer_destroy(text_writer);
    }

    mano_server_bot_send_entry(state, &message);
}

void mano_server_bot_announce_list(mano_server_state_t *state,
                                   uint32_t to_peer) {
    if (state == NULL) {
        return;
    }

    const mano_server_bots_t *controller =
        mano_server_state_data(state) != NULL
            ? (mano_server_bots_t *)mano_server_state_data(state)->bots
            : NULL;

    const mano_server_bot_list_t *bots =
        controller != NULL
            ? mano_server_bots_list((mano_server_bots_t *)controller)
            : NULL;

    mano_message_bot_list_t message;
    memset(&message, 0, sizeof(message));

    if (bots != NULL) {
        const size_t count =
            bots->count < MANO_MAX_PLAYERS ? bots->count : MANO_MAX_PLAYERS;

        message.count = (uint32_t)count;

        for (size_t index = 0U; index < count; ++index) {
            message.bots[index] = mano_bot_state_of(&bots->items[index]);
        }
    }

    (void)mano_server_state_send(state, to_peer, MANO_MSG_BOT_LIST, &message,
                                 sizeof(message), true);
}

void mano_server_bot_send_history(mano_server_state_t *state, uint32_t to_peer,
                                  const mano_message_bot_request_t *request) {
    if (state == NULL || request == NULL) {
        return;
    }

    const mano_server_bots_t *controller =
        mano_server_state_data(state) != NULL
            ? (mano_server_bots_t *)mano_server_state_data(state)->bots
            : NULL;

    const mano_server_bot_list_t *bots =
        controller != NULL
            ? mano_server_bots_list((mano_server_bots_t *)controller)
            : NULL;

    if (bots == NULL) {
        return;
    }

    const mano_server_bot_t *bot = mano_server_bots_by_id(
        (mano_server_bots_t *)controller, request->player_id);

    if (bot == NULL) {
        return;
    }

    size_t end = bot->context.count;

    while (end > 0U &&
           bot->context.items[end - 1U].ordinal >= request->before_ordinal) {
        --end;
    }

    const size_t count = request->count;
    const size_t begin = end > count ? end - count : 0U;

    for (size_t index = begin; index < end; ++index) {
        const mano_bot_context_entry_t *entry = &bot->context.items[index];

        mano_message_bot_entry_t message;
        memset(&message, 0, sizeof(message));
        message.player_id = bot->player_id;
        message.ordinal = entry->ordinal;
        message.kind = entry->kind;

        mano_wire_writer_t *speaker_writer =
            mano_wire_writer_create(message.speaker, sizeof(message.speaker));

        if (speaker_writer != NULL) {
            mano_wire_writer_copy(
                speaker_writer, entry->speaker,
                entry->speaker != NULL ? strlen(entry->speaker) : 0U);

            mano_wire_writer_destroy(speaker_writer);
        }

        const size_t text_size = entry->text != NULL ? strlen(entry->text) : 0U;
        const size_t clipped = mano_clip_entry_text(entry->text, text_size);

        mano_wire_writer_t *text_writer =
            mano_wire_writer_create(message.text, sizeof(message.text));

        if (text_writer != NULL) {
            mano_wire_writer_copy(text_writer, entry->text, clipped);
            mano_wire_writer_destroy(text_writer);
        }

        const mano_server_peer_t *peer =
            mano_server_peer_by_id(mano_server_state_data(state), to_peer);

        if (peer != NULL && peer->enet_peer != NULL) {
            (void)mano_server_packet_enqueue(peer->enet_peer,
                                             MANO_MSG_BOT_ENTRY, &message,
                                             sizeof(message), true);
        }
    }
}
