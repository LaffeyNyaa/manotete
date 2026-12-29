#ifndef MANO_GAME_NET_PROTOCOL_SCRIPT_TYPES_H
#define MANO_GAME_NET_PROTOCOL_SCRIPT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// Fixed wire layout of `mano_message_script_actor_t`.
typedef struct mano_message_script_actor {
    char sprite[MANO_NET_REL_CAPACITY];
    uint32_t position;
    uint8_t humanoid;
    uint8_t padding[3];
} mano_message_script_actor_t;

/// Fixed wire layout of `mano_message_script_state_t`.
typedef struct mano_message_script_state {
    uint8_t active;
    uint8_t padding[3];
    uint32_t total_lines;
    char name[MANO_NET_NAME_CAPACITY];
} mano_message_script_state_t;

/// Fixed wire layout of `mano_message_script_line_t`.
typedef struct mano_message_script_line {
    uint32_t line;
    uint32_t total_lines;
    uint32_t utterance;
    uint32_t music;
    uint32_t actor_count;
    int32_t scene;
    uint8_t voiced;
    uint8_t preset_voiced;
    uint8_t echo;
    uint8_t padding[1];
    char background[MANO_NET_REL_CAPACITY];
    char text[MANO_NET_CHAT_CAPACITY];
    char name[MANO_NET_NAME_CAPACITY];
    uint8_t color[3];
    uint8_t padding2[1];
    mano_message_script_actor_t actors[MANO_MAX_SCRIPT_ACTORS];
} mano_message_script_line_t;

#define MANO_MAX_ROOM_SCRIPTS 32

typedef enum mano_script_action {
    MANO_SCRIPT_ACTION_ADD = 0,
    MANO_SCRIPT_ACTION_REMOVE,
    MANO_SCRIPT_ACTION_PLAY,
    MANO_SCRIPT_ACTION_STOP,
} mano_script_action_t;

typedef enum mano_script_error {
    MANO_SCRIPT_ERROR_NONE = 0,
    MANO_SCRIPT_ERROR_NOTADMIN,
    MANO_SCRIPT_ERROR_DUPLICATENAME,
    MANO_SCRIPT_ERROR_CAPACITY,
    MANO_SCRIPT_ERROR_INVALIDNAME,
    MANO_SCRIPT_ERROR_INVALIDSNAPSHOT,
    MANO_SCRIPT_ERROR_SNAPSHOTMISSING,
    MANO_SCRIPT_ERROR_SNAPSHOTINVALID,
    MANO_SCRIPT_ERROR_SNAPSHOTTOOLARGE,
    MANO_SCRIPT_ERROR_NOTREADY,
    MANO_SCRIPT_ERROR_ALREADYPLAYING,
    MANO_SCRIPT_ERROR_NOTFOUND,
    MANO_SCRIPT_ERROR_STORAGEFAILED,
    MANO_SCRIPT_ERROR_UPLOADFAILED,
} mano_script_error_t;

/// Fixed wire layout of `mano_message_script_add_t`.
typedef struct mano_message_script_add {
    char name[MANO_NET_NAME_CAPACITY];
    char snapshot[MANO_NET_REL_CAPACITY];
} mano_message_script_add_t;

/// Fixed wire layout of `mano_message_script_remove_t`.
typedef struct mano_message_script_remove {
    char name[MANO_NET_NAME_CAPACITY];
} mano_message_script_remove_t;

/// Fixed wire layout of `mano_message_script_play_t`.
typedef struct mano_message_script_play {
    char name[MANO_NET_NAME_CAPACITY];
    int32_t teleport_scene;
    uint8_t has_teleport;
    uint8_t padding[3];
} mano_message_script_play_t;

/// Fixed wire layout of `mano_message_script_stop_t`.
typedef struct mano_message_script_stop {
    uint8_t unused;
} mano_message_script_stop_t;

/// Fixed wire layout of `mano_message_script_entry_t`.
typedef struct mano_message_script_entry {
    char name[MANO_NET_NAME_CAPACITY];
    uint32_t scenes;
    uint32_t lines;
    uint8_t uploading;
    uint8_t published;
    uint8_t synced;
    uint8_t padding[1];
} mano_message_script_entry_t;

/// Fixed wire layout of `mano_message_script_list_t`.
typedef struct mano_message_script_list {
    uint32_t count;
    uint32_t padding;
    mano_message_script_entry_t scripts[MANO_MAX_ROOM_SCRIPTS];
} mano_message_script_list_t;

/// Fixed wire layout of `mano_message_script_result_t`.
typedef struct mano_message_script_result {
    uint8_t ok;
    uint8_t action;
    uint8_t reason;
    uint8_t padding;
    char name[MANO_NET_NAME_CAPACITY];
} mano_message_script_result_t;

#endif // MANO_GAME_NET_PROTOCOL_SCRIPT_TYPES_H
