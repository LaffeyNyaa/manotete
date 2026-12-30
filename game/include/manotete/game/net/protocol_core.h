#ifndef MANO_GAME_NET_PROTOCOL_CORE_H
#define MANO_GAME_NET_PROTOCOL_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_core_types.h"

/// Wire protocol revision; both sides must agree on it and on the full game
/// version before either accepts a join.
#define MANO_PROTOCOL_VERSION 20U

/// Room capacity and fixed wire field capacities.
#define MANO_MAX_PLAYERS 32U
#define MANO_MAX_ROLES MANO_MAX_PLAYERS
#define MANO_NET_NAME_CAPACITY 64U
#define MANO_GAME_VERSION_CAPACITY 32U
#define MANO_NET_ID_CAPACITY 64U
#define MANO_NET_REL_CAPACITY 512U
#define MANO_NET_CHAT_CAPACITY 512U
#define MANO_NET_PASSWORD_CAPACITY 64U
#define MANO_NET_REASON_CAPACITY 128U
#define MANO_HASH_SIZE 32U
#define MANO_HASH_HEX_SIZE 65U
#define MANO_CHUNK_SIZE 16384U
#define MANO_MAX_TRANSFER_CHUNKS 4096U
#define MANO_MAX_PARALLEL_TRANSFERS 4U
#define MANO_MAX_OFFER_BYTES                                                   \
    ((uint64_t)MANO_CHUNK_SIZE * MANO_MAX_TRANSFER_CHUNKS)
#define MANO_MAX_SCENES 128U
#define MANO_NO_MUSIC_INDEX UINT32_MAX
#define MANO_MAX_SCRIPT_ACTORS 3U
#define MANO_MSG_COUNT 69U

/// @return Number of wire chunks a file of `total_size` bytes occupies.
uint32_t mano_chunk_count_of(uint64_t total_size);

/// @return The real message for `type`, or UNKNOWN when the wire integer is
/// outside the protocol's numbering.
mano_msg_t mano_msg_from_wire(uint32_t type);

/// @return The smallest payload a receiver must hold before reading a message.
size_t mano_message_min_size(mano_msg_t type);

/// @return Borrowed text inside a fixed wire field, bounded by `capacity` and
/// cut at its first NUL byte.
const char *mano_wire_text(const char *field, size_t capacity,
                           size_t *out_size);

/// @return True when a fixed `hello.game_version` equals `expected` in full.
bool mano_game_version_matches(const char *game_version,
                               size_t game_version_size, const char *expected,
                               size_t expected_size);

#endif // MANO_GAME_NET_PROTOCOL_CORE_H
