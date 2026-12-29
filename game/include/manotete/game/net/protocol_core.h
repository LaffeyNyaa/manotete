#ifndef MANO_GAME_NET_PROTOCOL_CORE_H
#define MANO_GAME_NET_PROTOCOL_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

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

/// Message identifiers carried as the ENet packet type.
typedef enum mano_msg {
    MANO_MSG_UNKNOWN = 0,
    MANO_MSG_HELLO,
    MANO_MSG_WELCOME,
    MANO_MSG_REJECT,
    MANO_MSG_ROOM_STATE,
    MANO_MSG_CATALOG_ENTRY,
    MANO_MSG_CATALOG_END,
    MANO_MSG_CATALOG_REMOVE,
    MANO_MSG_UPLOAD_OFFER,
    MANO_MSG_UPLOAD_END,
    MANO_MSG_UPLOAD_REQUEST,
    MANO_MSG_UPLOAD_DONE,
    MANO_MSG_RESOURCE_NEED,
    MANO_MSG_RESOURCE_PART,
    MANO_MSG_RESOURCE_READY,
    MANO_MSG_CATALOG_STATE,
    MANO_MSG_ENTER,
    MANO_MSG_READY,
    MANO_MSG_ENTER_ACCEPTED,
    MANO_MSG_CHAT,
    MANO_MSG_VOICE,
    MANO_MSG_COOLDOWN,
    MANO_MSG_MOVE,
    MANO_MSG_TELEPORT,
    MANO_MSG_STAND,
    MANO_MSG_EXPRESSION,
    MANO_MSG_ADMIN_LOGIN,
    MANO_MSG_ADMIN_RESULT,
    MANO_MSG_KICK,
    MANO_MSG_KICKED,
    MANO_MSG_PING,
    MANO_MSG_PONG,
    MANO_MSG_ROLES,
    MANO_MSG_ROLE_DENIED,
    MANO_MSG_ROLE_HISTORY,
    MANO_MSG_VOICE_STATUS,
    MANO_MSG_CHAT_REJECTED,
    MANO_MSG_WAIT_STATUS,
    MANO_MSG_GLOBAL_MUSIC,
    MANO_MSG_JOIN,
    MANO_MSG_ROOM_CLOSED,
    MANO_MSG_BOT_ADD,
    MANO_MSG_BOT_LIST_REQUEST,
    MANO_MSG_BOT_HISTORY_REQUEST,
    MANO_MSG_BOT_LIST,
    MANO_MSG_BOT_STATE,
    MANO_MSG_BOT_ENTRY,
    MANO_MSG_BOT_RESULT,
    MANO_MSG_BROADCAST,
    MANO_MSG_SCRIPT_STATE,
    MANO_MSG_SCRIPT_LINE,
    MANO_MSG_QUERY,
    MANO_MSG_QUERY_REPLY,
    MANO_MSG_SCRIPT_ADD,
    MANO_MSG_SCRIPT_REMOVE,
    MANO_MSG_SCRIPT_PLAY,
    MANO_MSG_SCRIPT_STOP,
    MANO_MSG_SCRIPT_LIST,
    MANO_MSG_SCRIPT_RESULT,
    MANO_MSG_ITEM_LIST_REQUEST,
    MANO_MSG_ITEM_CREATE,
    MANO_MSG_ITEM_UPDATE,
    MANO_MSG_ITEM_DELETE,
    MANO_MSG_ITEM_ACTION,
    MANO_MSG_ITEM_SYNC_CONFIRM,
    MANO_MSG_ITEM_LIST,
    MANO_MSG_ITEM_PENDING,
    MANO_MSG_ITEM_RESULT,
    MANO_MSG_ITEM_EVENT,
} mano_msg_t;

/// Resource kinds that travel through the room's content-addressed catalog.
typedef enum mano_resource_kind {
    MANO_RESOURCE_CHARACTER_JSON = 0,
    MANO_RESOURCE_CHARACTER_SPRITE,
    MANO_RESOURCE_CHARACTER_VOICE,
    MANO_RESOURCE_MAP_JSON,
    MANO_RESOURCE_MAP_THUMBNAIL,
    MANO_RESOURCE_MAP_SCENE,
    MANO_RESOURCE_MAP_MUSIC,
    MANO_RESOURCE_CHARACTER_PRESET_VOICE,
    MANO_RESOURCE_SCRIPT_JSON,
    MANO_RESOURCE_SCRIPT_VOICE,
    MANO_RESOURCE_SCRIPT_SNAPSHOT,
    MANO_RESOURCE_ITEM_IMAGE,
} mano_resource_kind_t;

/// Speaking-character status the host broadcasts after queuing an utterance.
typedef enum mano_voice_status_phase {
    MANO_VOICE_STATUS_CLEAR = 0,
    MANO_VOICE_STATUS_TRANSLATING,
    MANO_VOICE_STATUS_SYNTHESIZING,
} mano_voice_status_phase_t;

/// Why the host holds a client on the loading screen before letting it enter.
typedef enum mano_accept_wait {
    MANO_ACCEPT_WAIT_NONE = 0,
    MANO_ACCEPT_WAIT_READY,
    MANO_ACCEPT_WAIT_RESOURCES,
    MANO_ACCEPT_WAIT_UPLOADS,
    MANO_ACCEPT_WAIT_VOICE_ROLE,
    MANO_ACCEPT_WAIT_VOICE_PRINT,
} mano_accept_wait_t;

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
