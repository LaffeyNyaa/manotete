#ifndef MANO_GAME_NET_PROTOCOL_ROOM_TYPES_H
#define MANO_GAME_NET_PROTOCOL_ROOM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// Fixed wire layout of `mano_message_player_t`.
typedef struct mano_message_player {
    uint32_t id;
    uint32_t resource_owner;
    uint32_t stand;
    uint32_t expression;
    int32_t scene;
    uint16_t ping;
    uint8_t in_game;
    uint8_t joined;
    uint8_t synced;
    char nickname[MANO_NET_NAME_CAPACITY];
    char character_id[MANO_NET_ID_CAPACITY];
    char character_name[MANO_NET_NAME_CAPACITY];
    uint8_t color[3];
    uint8_t virtual_role;
    uint8_t observer;
    uint8_t bot;
    uint8_t padding[1];
} mano_message_player_t;

/// Fixed wire layout of `mano_message_hello_t`.
typedef struct mano_message_hello {
    uint32_t version;
    char nickname[MANO_NET_NAME_CAPACITY];
    char game_version[MANO_GAME_VERSION_CAPACITY];
    char player_uuid[MANO_NET_ID_CAPACITY];
    uint8_t padding[4];
} mano_message_hello_t;

/// Fixed wire layout of `mano_message_claim_t`.
typedef struct mano_message_claim {
    char character_id[MANO_NET_ID_CAPACITY];
    char character_name[MANO_NET_NAME_CAPACITY];
    uint8_t color[3];
    uint8_t padding[1];
} mano_message_claim_t;

/// Fixed wire layout of `mano_message_welcome_t`.
typedef struct mano_message_welcome {
    uint32_t player_id;
    uint32_t capacity;
    uint8_t voice_synthesis;
    uint8_t voice_translation;
    uint8_t has_thumbnail;
    uint8_t host_characters;
    uint8_t thumbnail[MANO_HASH_SIZE];
    char room_name[MANO_NET_NAME_CAPACITY];
    char map_id[MANO_NET_ID_CAPACITY];
    char map_name[MANO_NET_NAME_CAPACITY];
    uint8_t voice_online;
    uint8_t mt_online;
    uint8_t bots_enabled;
    uint8_t padding[1];
} mano_message_welcome_t;

/// Fixed wire layout of `mano_message_reject_t`.
typedef struct mano_message_reject {
    char reason[MANO_NET_REASON_CAPACITY];
} mano_message_reject_t;

/// Fixed wire layout of `mano_message_room_state_t`.
typedef struct mano_message_room_state {
    char room_name[MANO_NET_NAME_CAPACITY];
    char map_id[MANO_NET_ID_CAPACITY];
    char map_name[MANO_NET_NAME_CAPACITY];
    uint32_t capacity;
    uint32_t count;
    uint8_t voice_synthesis;
    uint8_t voice_translation;
    uint8_t padding[2];
    mano_message_player_t players[MANO_MAX_PLAYERS];
    uint8_t voice_online;
    uint8_t mt_online;
    uint8_t voice_fish;
    uint8_t voice_tone;
    uint32_t global_music_index;
} mano_message_room_state_t;

/// Fixed wire layout of `mano_message_enter_accepted_t`.
typedef struct mano_message_enter_accepted {
    int32_t scene;
    uint32_t player_id;
} mano_message_enter_accepted_t;

/// Fixed wire layout of `mano_message_wait_status_t`.
typedef struct mano_message_wait_status {
    uint32_t reason;
    uint32_t player;
    uint32_t missing;
    uint8_t padding[4];
} mano_message_wait_status_t;

/// Fixed wire layout of `mano_message_global_music_t`.
typedef struct mano_message_global_music {
    uint32_t index;
    uint32_t reserved;
} mano_message_global_music_t;

/// Fixed wire layout of `mano_message_move_t`.
typedef struct mano_message_move {
    int32_t scene;
} mano_message_move_t;

/// Fixed wire layout of `mano_message_teleport_t`.
typedef struct mano_message_teleport {
    uint32_t target;
} mano_message_teleport_t;

/// Fixed wire layout of `mano_message_stand_t`.
typedef struct mano_message_stand {
    uint32_t target;
} mano_message_stand_t;

/// Fixed wire layout of `mano_message_expression_t`.
typedef struct mano_message_expression {
    uint32_t index;
} mano_message_expression_t;

/// Fixed wire layout of `mano_message_admin_login_t`.
typedef struct mano_message_admin_login {
    char password[MANO_NET_PASSWORD_CAPACITY];
} mano_message_admin_login_t;

/// Fixed wire layout of `mano_message_admin_result_t`.
typedef struct mano_message_admin_result {
    uint8_t ok;
    uint8_t padding[3];
} mano_message_admin_result_t;

/// Fixed wire layout of `mano_message_kick_t`.
typedef struct mano_message_kick {
    uint32_t target;
} mano_message_kick_t;

/// Fixed wire layout of `mano_message_kicked_t`.
typedef struct mano_message_kicked {
    uint8_t reason;
    uint8_t padding[3];
} mano_message_kicked_t;

/// Fixed wire layout of `mano_message_ping_t`.
typedef struct mano_message_ping {
    uint32_t token;
} mano_message_ping_t;

/// Fixed wire layout of `mano_message_query_t`.
typedef struct mano_message_query {
    uint32_t token;
    uint32_t padding;
} mano_message_query_t;

/// Fixed wire layout of `mano_message_query_reply_t`.
typedef struct mano_message_query_reply {
    uint32_t token;
    uint16_t protocol;
    uint16_t padding;
    uint32_t capacity;
    uint32_t players;
    char room_name[MANO_NET_NAME_CAPACITY];
    char game_version[MANO_GAME_VERSION_CAPACITY];
} mano_message_query_reply_t;

/// Fixed wire layout of `mano_message_role_entry_t`.
typedef struct mano_message_role_entry {
    char character_id[MANO_NET_ID_CAPACITY];
    char character_name[MANO_NET_NAME_CAPACITY];
    uint8_t color[3];
    uint8_t unique;
    uint8_t taken;
    uint8_t has_preview;
    uint8_t padding[1];
    uint8_t preview[MANO_HASH_SIZE];
} mano_message_role_entry_t;

/// Fixed wire layout of `mano_message_roles_t`.
typedef struct mano_message_roles {
    uint32_t count;
    uint32_t padding;
    mano_message_role_entry_t roles[MANO_MAX_ROLES];
} mano_message_roles_t;

/// Fixed wire layout of `mano_message_role_denied_t`.
typedef struct mano_message_role_denied {
    char character_id[MANO_NET_ID_CAPACITY];
} mano_message_role_denied_t;

/// Fixed wire layout of `mano_message_room_closed_t`.
typedef struct mano_message_room_closed {
    char reason[MANO_NET_REASON_CAPACITY];
} mano_message_room_closed_t;

#endif // MANO_GAME_NET_PROTOCOL_ROOM_TYPES_H
