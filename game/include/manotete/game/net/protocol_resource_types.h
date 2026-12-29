#ifndef MANO_GAME_NET_PROTOCOL_RESOURCE_TYPES_H
#define MANO_GAME_NET_PROTOCOL_RESOURCE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// Fixed wire layout of `mano_message_catalog_entry_t`.
typedef struct mano_message_catalog_entry {
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t size;
    uint32_t owner;
    uint8_t kind;
    uint8_t available;
    uint8_t padding[2];
    char rel[MANO_NET_REL_CAPACITY];
} mano_message_catalog_entry_t;

/// Fixed wire layout of `mano_message_catalog_end_t`.
typedef struct mano_message_catalog_end {
    uint32_t count;
} mano_message_catalog_end_t;

/// Fixed wire layout of `mano_message_catalog_remove_t`.
typedef struct mano_message_catalog_remove {
    uint32_t owner;
} mano_message_catalog_remove_t;

/// Fixed wire layout of `mano_message_upload_offer_t`.
typedef struct mano_message_upload_offer {
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t size;
    uint32_t owner;
    uint8_t kind;
    uint8_t padding[3];
    char rel[MANO_NET_REL_CAPACITY];
} mano_message_upload_offer_t;

/// Fixed wire layout of `mano_message_upload_end_t`.
typedef struct mano_message_upload_end {
    uint32_t count;
} mano_message_upload_end_t;

/// Fixed wire layout of `mano_message_upload_request_t`.
typedef struct mano_message_upload_request {
    uint8_t hash[MANO_HASH_SIZE];
} mano_message_upload_request_t;

/// Fixed wire layout of `mano_message_upload_done_t`.
typedef struct mano_message_upload_done {
    uint32_t unused;
} mano_message_upload_done_t;

/// Fixed wire layout of `mano_message_resource_need_t`.
typedef struct mano_message_resource_need {
    uint8_t hash[MANO_HASH_SIZE];
} mano_message_resource_need_t;

/// Fixed wire layout of `mano_message_resource_part_t`.
typedef struct mano_message_resource_part {
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t chunk_index;
    uint32_t chunk_count;
    uint32_t total_size;
    uint16_t bytes;
    uint16_t padding;
} mano_message_resource_part_t;

/// Fixed wire layout of `mano_message_catalog_state_t`.
typedef struct mano_message_catalog_state {
    uint32_t missing;
} mano_message_catalog_state_t;

/// Fixed wire layout of `mano_message_resource_ready_t`.
typedef struct mano_message_resource_ready {
    uint8_t hash[MANO_HASH_SIZE];
} mano_message_resource_ready_t;

#endif // MANO_GAME_NET_PROTOCOL_RESOURCE_TYPES_H
