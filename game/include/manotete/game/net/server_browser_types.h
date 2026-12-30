#ifndef MANO_GAME_NET_SERVER_BROWSER_TYPES_H
#define MANO_GAME_NET_SERVER_BROWSER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/net_collections.h"

/// Most saved servers the join list may show.
#define MANO_MAX_SAVED_SERVERS MANO_LOBBY_SERVER_LIMIT

/// Result of editing the saved server list.
typedef enum mano_server_edit {
    MANO_SERVER_EDIT_OK = 0,
    MANO_SERVER_EDIT_INVALID,
    MANO_SERVER_EDIT_DUPLICATE,
    MANO_SERVER_EDIT_FULL,
} mano_server_edit_t;

/// Reachability of one saved server.
typedef enum mano_server_reach {
    MANO_SERVER_REACH_UNKNOWN = 0,
    MANO_SERVER_REACH_ONLINE,
    MANO_SERVER_REACH_OFFLINE,
    MANO_SERVER_REACH_INCOMPATIBLE,
} mano_server_reach_t;

/// Latest query answer for one saved address.
typedef struct mano_server_probe_status {
    mano_server_reach_t reach;
    char *name;
    uint32_t players;
    uint32_t capacity;
    uint32_t latency_ms;
    bool protocol_mismatch;
} mano_server_probe_status_t;

typedef struct mano_server_probe_status_list {
    mano_server_probe_status_t *items;
    size_t count;
    size_t capacity;
} mano_server_probe_status_list_t;

/// One saved-server row before ordering.
typedef struct mano_server_rank {
    size_t index;
    mano_server_reach_t reach;
    uint32_t latency_ms;
} mano_server_rank_t;

typedef struct mano_server_rank_list {
    mano_server_rank_t *items;
    size_t count;
    size_t capacity;
} mano_server_rank_list_t;

#endif // MANO_GAME_NET_SERVER_BROWSER_TYPES_H
