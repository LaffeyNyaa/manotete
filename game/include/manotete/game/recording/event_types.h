#ifndef MANO_GAME_RECORDING_EVENT_TYPES_H
#define MANO_GAME_RECORDING_EVENT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// -1 is the contract value for an utterance whose scene is unknown.
#define MANO_NO_SCENE_JOURNAL_VALUE (-1)

#define MANO_RECORDING_PROTOCOL_VERSION 20U
#define MANO_RECORDING_MAX_PLAYERS 32U
#define MANO_RECORDING_MAX_SCRIPT_ACTORS 3U
#define MANO_RECORDING_NO_MUSIC_INDEX UINT32_MAX
#define MANO_RECORDING_NAME_CAPACITY 64U
#define MANO_RECORDING_ID_CAPACITY 64U
#define MANO_RECORDING_REL_CAPACITY 512U
#define MANO_RECORDING_CHAT_CAPACITY 512U
#define MANO_RECORDING_ITEM_NAME_CAPACITY 64U
#define MANO_RECORDING_ITEM_DESCRIPTION_CAPACITY 1024U
#define MANO_RECORDING_HASH_SIZE 32U

/// The kinds of event a recording journal carries, in wire order. Unknown lets
/// a newer format's events be skipped without rejecting the journal.
typedef enum mano_event_kind {
    MANO_EVENT_KIND_ROOM = 0,
    MANO_EVENT_KIND_CHAT,
    MANO_EVENT_KIND_VOICE,
    MANO_EVENT_KIND_VOICE_STATUS,
    MANO_EVENT_KIND_MUSIC,
    MANO_EVENT_KIND_SCRIPT_STATE,
    MANO_EVENT_KIND_SCRIPT_LINE,
    MANO_EVENT_KIND_ITEM,
    MANO_EVENT_KIND_UNKNOWN,
} mano_event_kind_t;

/// One player of a recorded room snapshot, kept in its wire layout.
typedef struct mano_recording_message_player {
    uint32_t id;
    uint32_t resource_owner;
    uint32_t stand;
    uint32_t expression;
    int32_t scene;
    uint16_t ping;
    uint8_t in_game;
    uint8_t joined;
    uint8_t synced;
    char nickname[MANO_RECORDING_NAME_CAPACITY];
    char character_id[MANO_RECORDING_ID_CAPACITY];
    char character_name[MANO_RECORDING_NAME_CAPACITY];
    uint8_t color[3];
    uint8_t virtual_role;
    uint8_t observer;
    uint8_t bot;
} mano_recording_message_player_t;

/// One complete room snapshot, exactly as the server broadcast it.
typedef struct mano_recording_room_event {
    char room_name[MANO_RECORDING_NAME_CAPACITY];
    char map_id[MANO_RECORDING_ID_CAPACITY];
    char map_name[MANO_RECORDING_NAME_CAPACITY];
    uint32_t capacity;
    uint32_t count;
    uint8_t voice_synthesis;
    uint8_t voice_translation;
    uint8_t voice_online;
    uint8_t mt_online;
    uint8_t voice_fish;
    uint8_t voice_tone;
    mano_recording_message_player_t players[MANO_RECORDING_MAX_PLAYERS];
} mano_recording_room_event_t;

/// One utterance, timed at the moment its text appeared.
typedef struct mano_recording_chat_event {
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
    uint32_t utterance;
    bool preset_voiced;
    char *text;
} mano_recording_chat_event_t;

/// One completed voice clip. It sounds over `[start_ms, start_ms +
/// duration_ms)`, whose start is what playback schedules by; the journal line
/// itself may be stamped later, when encoding finished.
typedef struct mano_recording_voice_event {
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
    uint32_t utterance;
    uint64_t start_ms;
    uint64_t duration_ms;
    char *file;
} mano_recording_voice_event_t;

typedef struct mano_recording_voice_status_event {
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
    uint32_t phase;
} mano_recording_voice_status_event_t;

typedef struct mano_recording_music_event {
    uint32_t index;
} mano_recording_music_event_t;

typedef struct mano_recording_script_actor_event {
    char *sprite;
    uint32_t position;
    bool humanoid;
} mano_recording_script_actor_event_t;

/// List of staged actors of one script line.
typedef struct mano_recording_script_actor_list {
    mano_recording_script_actor_event_t *items;
    size_t count;
    size_t capacity;
} mano_recording_script_actor_list_t;

typedef struct mano_recording_script_state_event {
    bool active;
    char *name;
    uint32_t total_lines;
} mano_recording_script_state_event_t;

typedef struct mano_recording_script_line_event {
    uint32_t line;
    uint32_t total_lines;
    uint32_t utterance;
    bool voiced;
    bool preset_voiced;
    bool echo;
    char *background;
    char *name;
    uint8_t color[3];
    char *text;
    mano_recording_script_actor_list_t actors;
} mano_recording_script_line_event_t;

/// One authoritative item action outcome, kept in its wire layout.
typedef struct mano_recording_item_event {
    uint32_t actor;
    uint32_t item;
    uint32_t target;
    int32_t scene;
    uint32_t image_size;
    uint8_t kind;
    uint8_t found;
    uint8_t has_image;
    uint8_t view;
    uint8_t image_hash[MANO_RECORDING_HASH_SIZE];
    char item_name[MANO_RECORDING_ITEM_NAME_CAPACITY];
    char item_description[MANO_RECORDING_ITEM_DESCRIPTION_CAPACITY];
    char actor_name[MANO_RECORDING_NAME_CAPACITY];
    char target_name[MANO_RECORDING_NAME_CAPACITY];
    char actor_nickname[MANO_RECORDING_NAME_CAPACITY];
} mano_recording_item_event_t;

/// One journal event: only the variant named by `kind` is meaningful.
typedef struct mano_recording_event {
    uint64_t time_ms;
    mano_event_kind_t kind;
    mano_recording_room_event_t room;
    mano_recording_chat_event_t chat;
    mano_recording_voice_event_t voice;
    mano_recording_voice_status_event_t status;
    mano_recording_music_event_t music;
    mano_recording_script_state_event_t script_state;
    mano_recording_script_line_event_t script_line;
    mano_recording_item_event_t item;
} mano_recording_event_t;

/// List of owned events.
typedef struct mano_recording_event_list {
    mano_recording_event_t *items;
    size_t count;
    size_t capacity;
} mano_recording_event_list_t;

#endif // MANO_GAME_RECORDING_EVENT_TYPES_H
