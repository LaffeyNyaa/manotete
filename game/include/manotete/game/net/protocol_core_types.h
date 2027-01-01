#ifndef MANO_GAME_NET_PROTOCOL_CORE_TYPES_H
#define MANO_GAME_NET_PROTOCOL_CORE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Message identifiers carried as the transport packet type.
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
