#include "manotete/game/net/protocol_wire.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_wire_tlv.h"

#define MANO_WIRE_TAG_ROOM_NAME 1U
#define MANO_WIRE_TAG_MAP_ID 2U
#define MANO_WIRE_TAG_MAP_NAME 3U
#define MANO_WIRE_TAG_ROOM_CAPACITY 4U
#define MANO_WIRE_TAG_ROOM_FLAGS 5U
#define MANO_WIRE_TAG_GLOBAL_MUSIC 6U
#define MANO_WIRE_TAG_PLAYERS 7U

#define MANO_WIRE_ROOM_FLAG_VOICE_SYNTHESIS (1U << 0U)
#define MANO_WIRE_ROOM_FLAG_VOICE_TRANSLATION (1U << 1U)
#define MANO_WIRE_ROOM_FLAG_VOICE_ONLINE (1U << 2U)
#define MANO_WIRE_ROOM_FLAG_MT_ONLINE (1U << 3U)
#define MANO_WIRE_ROOM_FLAG_VOICE_FISH (1U << 4U)
#define MANO_WIRE_ROOM_FLAG_VOICE_TONE (1U << 5U)

#define MANO_WIRE_PLAYER_FLAG_IN_GAME (1U << 0U)
#define MANO_WIRE_PLAYER_FLAG_JOINED (1U << 1U)
#define MANO_WIRE_PLAYER_FLAG_SYNCED (1U << 2U)
#define MANO_WIRE_PLAYER_FLAG_VIRTUAL (1U << 3U)
#define MANO_WIRE_PLAYER_FLAG_OBSERVER (1U << 4U)
#define MANO_WIRE_PLAYER_FLAG_BOT (1U << 5U)

#define MANO_WIRE_LIMIT_SMALL 65535U

static mano_status_t write_player(mano_wire_tlv_writer_t *writer,
                                  const mano_message_player_t *player) {
    uint8_t flags = 0U;

    if (player->in_game) {
        flags |= MANO_WIRE_PLAYER_FLAG_IN_GAME;
    }

    if (player->joined) {
        flags |= MANO_WIRE_PLAYER_FLAG_JOINED;
    }

    if (player->synced) {
        flags |= MANO_WIRE_PLAYER_FLAG_SYNCED;
    }

    if (player->virtual_role) {
        flags |= MANO_WIRE_PLAYER_FLAG_VIRTUAL;
    }

    if (player->observer) {
        flags |= MANO_WIRE_PLAYER_FLAG_OBSERVER;
    }

    if (player->bot) {
        flags |= MANO_WIRE_PLAYER_FLAG_BOT;
    }

    return mano_wire_tlv_number(writer, player->id) &&
           mano_wire_tlv_number(writer, player->resource_owner) == MANO_OK &&
           mano_wire_tlv_number(writer, player->stand) == MANO_OK &&
           mano_wire_tlv_number(writer, player->expression) == MANO_OK &&
           mano_wire_tlv_number(writer, (uint32_t)player->scene) == MANO_OK &&
           mano_wire_tlv_small(writer, player->ping) == MANO_OK &&
           mano_wire_tlv_byte(writer, flags) == MANO_OK &&
           mano_wire_tlv_push(writer, player->color, sizeof(player->color)) ==
               MANO_OK &&
           mano_wire_tlv_prefixed(writer, player->nickname,
                                  MANO_NET_NAME_CAPACITY) == MANO_OK &&
           mano_wire_tlv_prefixed(writer, player->character_id,
                                  MANO_NET_ID_CAPACITY) == MANO_OK &&
           mano_wire_tlv_prefixed(writer, player->character_name,
                                  MANO_NET_NAME_CAPACITY);
}

static mano_status_t read_player(mano_wire_tlv_reader_t *reader,
                                 mano_message_player_t *player) {
    uint8_t flags = 0U;
    const uint8_t *color = NULL;

    if (mano_wire_tlv_read_number(reader, &player->id) != MANO_OK ||
        mano_wire_tlv_read_number(reader, &player->resource_owner) != MANO_OK ||
        mano_wire_tlv_read_number(reader, &player->stand) != MANO_OK ||
        mano_wire_tlv_read_number(reader, &player->expression) != MANO_OK ||
        mano_wire_tlv_read_number(reader, (uint32_t *)&player->scene) !=
            MANO_OK ||
        mano_wire_tlv_read_small(reader, &player->ping) != MANO_OK ||
        mano_wire_tlv_read_byte(reader, &flags) != MANO_OK ||
        mano_wire_tlv_read_raw(reader, sizeof(player->color), &color) !=
            MANO_OK ||
        mano_wire_tlv_read_prefixed(reader, player->nickname,
                                    MANO_NET_NAME_CAPACITY) != MANO_OK ||
        mano_wire_tlv_read_prefixed(reader, player->character_id,
                                    MANO_NET_ID_CAPACITY) != MANO_OK ||
        mano_wire_tlv_read_prefixed(reader, player->character_name,
                                    MANO_NET_NAME_CAPACITY) != MANO_OK) {
        return MANO_ERR_IO;
    }

    player->in_game = (flags & MANO_WIRE_PLAYER_FLAG_IN_GAME) != 0U;
    player->joined = (flags & MANO_WIRE_PLAYER_FLAG_JOINED) != 0U;
    player->synced = (flags & MANO_WIRE_PLAYER_FLAG_SYNCED) != 0U;
    player->virtual_role = (flags & MANO_WIRE_PLAYER_FLAG_VIRTUAL) != 0U;
    player->observer = (flags & MANO_WIRE_PLAYER_FLAG_OBSERVER) != 0U;
    player->bot = (flags & MANO_WIRE_PLAYER_FLAG_BOT) != 0U;
    memcpy(player->color, color, sizeof(player->color));
    return MANO_OK;
}

mano_status_t
mano_protocol_wire_encode_room_state(const mano_message_room_state_t *room,
                                     mano_byte_list_t *packet) {
    if (room == NULL || packet == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_wire_tlv_writer_t writer = {packet};
    uint8_t flags = 0U;

    if (room->voice_synthesis) {
        flags |= MANO_WIRE_ROOM_FLAG_VOICE_SYNTHESIS;
    }

    if (room->voice_translation) {
        flags |= MANO_WIRE_ROOM_FLAG_VOICE_TRANSLATION;
    }

    if (room->voice_online) {
        flags |= MANO_WIRE_ROOM_FLAG_VOICE_ONLINE;
    }

    if (room->mt_online) {
        flags |= MANO_WIRE_ROOM_FLAG_MT_ONLINE;
    }

    if (room->voice_fish) {
        flags |= MANO_WIRE_ROOM_FLAG_VOICE_FISH;
    }

    if (room->voice_tone) {
        flags |= MANO_WIRE_ROOM_FLAG_VOICE_TONE;
    }

    const uint32_t count =
        room->count <= MANO_MAX_PLAYERS ? room->count : MANO_MAX_PLAYERS;

    if (mano_wire_tlv_field_text(&writer, MANO_WIRE_TAG_ROOM_NAME,
                                 room->room_name,
                                 MANO_NET_NAME_CAPACITY) != MANO_OK ||
        mano_wire_tlv_field_text(&writer, MANO_WIRE_TAG_MAP_ID, room->map_id,
                                 MANO_NET_ID_CAPACITY) != MANO_OK ||
        mano_wire_tlv_field_text(&writer, MANO_WIRE_TAG_MAP_NAME,
                                 room->map_name,
                                 MANO_NET_NAME_CAPACITY) != MANO_OK ||
        mano_wire_tlv_field_number(&writer, MANO_WIRE_TAG_ROOM_CAPACITY,
                                   room->capacity) != MANO_OK ||
        mano_wire_tlv_field_byte(&writer, MANO_WIRE_TAG_ROOM_FLAGS, flags) !=
            MANO_OK ||
        mano_wire_tlv_field_number(&writer, MANO_WIRE_TAG_GLOBAL_MUSIC,
                                   room->global_music_index) != MANO_OK ||
        mano_wire_tlv_head(&writer, MANO_WIRE_TAG_PLAYERS, 0U) != MANO_OK ||
        mano_wire_tlv_small(&writer, (uint16_t)count) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const size_t length_at = packet->count - 3U;
    const size_t body_start = packet->count;

    for (uint32_t index = 0U; index < count; ++index) {
        if (write_player(&writer, &room->players[index]) != MANO_OK) {
            return MANO_ERR_ALLOC;
        }
    }

    const size_t body = packet->count - body_start;

    if (body > MANO_WIRE_LIMIT_SMALL) {
        return MANO_ERR_RANGE;
    }

    const uint16_t length = (uint16_t)body;
    packet->items[length_at] = (uint8_t)(length & 0xFFU);
    packet->items[length_at + 1U] = (uint8_t)(length >> 8U);
    return MANO_OK;
}

static mano_status_t read_room_flags(mano_wire_tlv_reader_t *value,
                                     mano_message_room_state_t *parsed) {
    uint8_t flags = 0U;

    if (mano_wire_tlv_read_byte(value, &flags) != MANO_OK) {
        return MANO_ERR_IO;
    }

    parsed->voice_synthesis =
        (flags & MANO_WIRE_ROOM_FLAG_VOICE_SYNTHESIS) != 0U;

    parsed->voice_translation =
        (flags & MANO_WIRE_ROOM_FLAG_VOICE_TRANSLATION) != 0U;

    parsed->voice_online = (flags & MANO_WIRE_ROOM_FLAG_VOICE_ONLINE) != 0U;
    parsed->mt_online = (flags & MANO_WIRE_ROOM_FLAG_MT_ONLINE) != 0U;
    parsed->voice_fish = (flags & MANO_WIRE_ROOM_FLAG_VOICE_FISH) != 0U;
    parsed->voice_tone = (flags & MANO_WIRE_ROOM_FLAG_VOICE_TONE) != 0U;
    return MANO_OK;
}

static mano_status_t read_room_players(mano_wire_tlv_reader_t *value,
                                       mano_message_room_state_t *parsed) {
    uint16_t count = 0U;

    if (mano_wire_tlv_read_small(value, &count) != MANO_OK ||
        count > MANO_MAX_PLAYERS) {
        return MANO_ERR_IO;
    }

    for (uint16_t index = 0U; index < count; ++index) {
        if (read_player(value, &parsed->players[index]) != MANO_OK) {
            return MANO_ERR_IO;
        }
    }

    parsed->count = count;
    return MANO_OK;
}

mano_status_t
mano_protocol_wire_decode_room_state(const uint8_t *packet, size_t packet_size,
                                     mano_message_room_state_t *room) {
    if (room == NULL) {
        return MANO_ERR_PARSE;
    }

    mano_message_room_state_t parsed;
    memset(&parsed, 0, sizeof(parsed));
    mano_wire_tlv_reader_t scan;
    mano_wire_tlv_reader_init(&scan, packet, packet_size);

    while (mano_wire_tlv_remaining(&scan) > 0U) {
        uint8_t tag = 0U;
        mano_wire_tlv_reader_t value;

        if (!mano_wire_tlv_next_field(&scan, &tag, &value)) {
            return MANO_ERR_PARSE;
        }

        switch (tag) {
        case MANO_WIRE_TAG_ROOM_NAME:
            if (mano_wire_tlv_read_whole(&value, parsed.room_name,
                                         MANO_NET_NAME_CAPACITY) != MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        case MANO_WIRE_TAG_MAP_ID:
            if (mano_wire_tlv_read_whole(&value, parsed.map_id,
                                         MANO_NET_ID_CAPACITY) != MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        case MANO_WIRE_TAG_MAP_NAME:
            if (mano_wire_tlv_read_whole(&value, parsed.map_name,
                                         MANO_NET_NAME_CAPACITY) != MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        case MANO_WIRE_TAG_ROOM_CAPACITY:
            if (mano_wire_tlv_read_number(&value, &parsed.capacity) !=
                MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        case MANO_WIRE_TAG_ROOM_FLAGS:
            if (read_room_flags(&value, &parsed) != MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        case MANO_WIRE_TAG_GLOBAL_MUSIC:
            if (mano_wire_tlv_read_number(&value, &parsed.global_music_index) !=
                MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        case MANO_WIRE_TAG_PLAYERS:
            if (read_room_players(&value, &parsed) != MANO_OK) {
                return MANO_ERR_PARSE;
            }

            break;

        default:
            break;
        }
    }

    if (scan.failed) {
        return MANO_ERR_PARSE;
    }

    *room = parsed;
    return MANO_OK;
}
