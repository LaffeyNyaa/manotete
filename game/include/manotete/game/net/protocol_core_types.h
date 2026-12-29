#ifndef MANO_GAME_NET_PROTOCOL_CORE_TYPES_H
#define MANO_GAME_NET_PROTOCOL_CORE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// Fixed wire layout of `mano_resource_part_span_t`.
typedef struct mano_resource_part_span {
    uint32_t offset;
    uint32_t bytes;
} mano_resource_part_span_t;

/// Fixed wire layout of `mano_resource_chunk_header_t`.
typedef struct mano_resource_chunk_header {
    uint32_t chunk_index;
    uint32_t chunk_count;
    uint32_t total_size;
} mano_resource_chunk_header_t;

#endif // MANO_GAME_NET_PROTOCOL_CORE_TYPES_H
