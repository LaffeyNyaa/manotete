#ifndef MANO_GAME_NET_PROTOCOL_ITEM_TYPES_H
#define MANO_GAME_NET_PROTOCOL_ITEM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol_core.h"

/// Fixed wire layout of `mano_message_item_record_t`.
typedef struct mano_message_item_record {
    uint32_t id;
    int32_t scene;
    uint8_t location_kind;
    uint8_t has_image;
    uint8_t padding[2];
    uint32_t image_size;
    uint8_t image_hash[MANO_HASH_SIZE];
    char character_id[MANO_NET_ID_CAPACITY];
    char player_uuid[MANO_NET_ID_CAPACITY];
    char nickname[MANO_NET_NAME_CAPACITY];
    char character_name[MANO_NET_NAME_CAPACITY];
    char name[MANO_ITEM_NAME_CAPACITY];
    char description[MANO_ITEM_DESCRIPTION_CAPACITY];
} mano_message_item_record_t;

/// Fixed wire layout of `mano_message_item_list_t`.
typedef struct mano_message_item_list {
    uint32_t generation;
    uint32_t count;
    uint32_t pending;
    uint32_t padding;
} mano_message_item_list_t;

/// Fixed wire layout of `mano_message_item_delete_t`.
typedef struct mano_message_item_delete {
    uint32_t id;
} mano_message_item_delete_t;

/// Fixed wire layout of `mano_message_item_action_request_t`.
typedef struct mano_message_item_action_request {
    uint32_t item;
    uint32_t target;
    uint8_t action;
    uint8_t padding[3];
} mano_message_item_action_request_t;

/// Fixed wire layout of `mano_message_item_sync_confirm_t`.
typedef struct mano_message_item_sync_confirm {
    uint32_t generation;
    uint32_t padding;
} mano_message_item_sync_confirm_t;

typedef enum mano_item_error {
    MANO_ITEM_ERROR_NONE = 0,
    MANO_ITEM_ERROR_NOTADMIN,
    MANO_ITEM_ERROR_INVALIDNAME,
    MANO_ITEM_ERROR_CAPACITY,
    MANO_ITEM_ERROR_NOTFOUND,
    MANO_ITEM_ERROR_INVALIDLOCATION,
    MANO_ITEM_ERROR_INVALIDIMAGE,
    MANO_ITEM_ERROR_PENDING,
} mano_item_error_t;

/// Fixed wire layout of `mano_message_item_result_t`.
typedef struct mano_message_item_result {
    uint8_t ok;
    uint8_t action;
    uint8_t reason;
    uint8_t padding;
    uint32_t item_id;
} mano_message_item_result_t;

/// Fixed wire layout of `mano_message_item_event_t`.
typedef struct mano_message_item_event {
    uint32_t actor;
    uint32_t item;
    uint32_t target;
    int32_t scene;
    uint32_t image_size;
    uint8_t kind;
    uint8_t found;
    uint8_t has_image;
    uint8_t view;
    uint8_t image_hash[MANO_HASH_SIZE];
    char item_name[MANO_ITEM_NAME_CAPACITY];
    char item_description[MANO_ITEM_DESCRIPTION_CAPACITY];
    char actor_name[MANO_NET_NAME_CAPACITY];
    char target_name[MANO_NET_NAME_CAPACITY];
    char actor_nickname[MANO_NET_NAME_CAPACITY];
} mano_message_item_event_t;

#endif // MANO_GAME_NET_PROTOCOL_ITEM_TYPES_H
