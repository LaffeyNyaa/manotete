#ifndef MANO_GAME_NET_PROTOCOL_BOT_TYPES_H
#define MANO_GAME_NET_PROTOCOL_BOT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

typedef enum mano_bot_status {
    MANO_BOT_STATUS_WAITINGSYNC = 0,
    MANO_BOT_STATUS_JOINED,
    MANO_BOT_STATUS_THINKING,
    MANO_BOT_STATUS_REMOVED,
} mano_bot_status_t;

typedef enum mano_bot_entry_kind {
    MANO_BOT_ENTRY_KIND_SITUATIONAL = 0,
    MANO_BOT_ENTRY_KIND_HEARD,
    MANO_BOT_ENTRY_KIND_REPLY,
    MANO_BOT_ENTRY_KIND_TOOLCALL,
    MANO_BOT_ENTRY_KIND_TOOLRESULT,
    MANO_BOT_ENTRY_KIND_NOTICE,
    MANO_BOT_ENTRY_KIND_OBSERVED,
} mano_bot_entry_kind_t;

typedef enum mano_bot_add_reason {
    MANO_BOT_ADD_REASON_NONE = 0,
    MANO_BOT_ADD_REASON_NOTENABLED,
    MANO_BOT_ADD_REASON_NOCONFIG,
    MANO_BOT_ADD_REASON_CAPACITY,
    MANO_BOT_ADD_REASON_CHARACTERUNAVAILABLE,
    MANO_BOT_ADD_REASON_NOTADMIN,
} mano_bot_add_reason_t;

#define MANO_BOT_ENTRY_CAPACITY 1024

/// Fixed wire layout of `mano_message_bot_state_t`.
typedef struct mano_message_bot_state {
    uint32_t player_id;
    uint32_t context_tokens;
    uint16_t cache_permille;
    uint8_t status;
    uint8_t padding[1];
    char character_name[MANO_NET_NAME_CAPACITY];
} mano_message_bot_state_t;

/// Fixed wire layout of `mano_message_bot_entry_t`.
typedef struct mano_message_bot_entry {
    uint32_t player_id;
    uint32_t ordinal;
    uint8_t kind;
    uint8_t padding[3];
    char speaker[MANO_NET_NAME_CAPACITY];
    char text[MANO_BOT_ENTRY_CAPACITY];
} mano_message_bot_entry_t;

/// Fixed wire layout of `mano_message_bot_request_t`.
typedef struct mano_message_bot_request {
    uint32_t player_id;
    uint32_t before_ordinal;
    uint16_t count;
    uint16_t padding;
} mano_message_bot_request_t;

/// Fixed wire layout of `mano_message_bot_list_t`.
typedef struct mano_message_bot_list {
    uint32_t count;
    uint32_t padding;
    mano_message_bot_state_t bots[MANO_MAX_PLAYERS];
} mano_message_bot_list_t;

/// Fixed wire layout of `mano_message_bot_result_t`.
typedef struct mano_message_bot_result {
    uint8_t ok;
    uint8_t reason;
    uint8_t padding[2];
} mano_message_bot_result_t;

#endif // MANO_GAME_NET_PROTOCOL_BOT_TYPES_H
