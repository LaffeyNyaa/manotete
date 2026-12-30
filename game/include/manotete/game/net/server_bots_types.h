#ifndef MANO_GAME_NET_SERVER_BOTS_TYPES_H
#define MANO_GAME_NET_SERVER_BOTS_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/bot_brain_types.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol_bot_types.h"
#include "manotete/game/net/protocol_chat_types.h"
#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/play/room_types.h"

/// Base id of computer players, clear of connected peer ids.
#define MANO_BOT_PLAYER_ID_BASE 0x40000000U

/// Host-side byte budget of one bot's conversation context.
#define MANO_BOT_CONTEXT_BYTES (512U * 1024U)
#define MANO_BOT_UNFOLDED_BYTES (MANO_BOT_CONTEXT_BYTES / 4U)
#define MANO_BOT_CALL_INTERVAL_MS 10000ULL

/// Ring capacity of one bot's outstanding voice waits.
#define MANO_BOT_VOICE_WAIT_LIMIT 4U

/// One conversation entry a bot keeps in its context.
typedef struct mano_bot_context_entry {
    uint8_t kind;
    char *speaker;
    char *text;
    uint32_t ordinal;
} mano_bot_context_entry_t;

typedef struct mano_bot_context_list {
    mano_bot_context_entry_t *items;
    size_t count;
    size_t capacity;
} mano_bot_context_list_t;

/// Where a heard utterance came from.
typedef struct mano_chat_source {
    uint32_t speaker_id;
    bool has_scene;
    int32_t scene;
} mano_chat_source_t;

/// One utterance whose audio must finish before a bot's next call may open.
typedef struct mano_bot_voice_wait {
    uint32_t utterance;
    bool has_scene;
    int32_t scene;
} mano_bot_voice_wait_t;

/// One expression of a bot's parsed character document.
typedef struct mano_bot_expression_data {
    char *name;
    char *rel;
    bool non_humanoid;
} mano_bot_expression_data_t;

typedef struct mano_bot_expression_data_list {
    mano_bot_expression_data_t *items;
    size_t count;
    size_t capacity;
} mano_bot_expression_data_list_t;

/// One canned preset of a bot's parsed character document.
typedef struct mano_bot_preset_data {
    char *name;
    char *text;
    char *voice_rel;
} mano_bot_preset_data_t;

typedef struct mano_bot_preset_data_list {
    mano_bot_preset_data_t *items;
    size_t count;
    size_t capacity;
} mano_bot_preset_data_list_t;

/// One character's data, persona and sprite rels as a bot reads them.
typedef struct mano_bot_character_data {
    char *id;
    char *name;
    uint8_t color[3];
    uint8_t gender;
    uint8_t speech_language;
    bool humanoid;
    char *voice_rel;
    char *fish_audio_voice;
    char *persona;
    mano_bot_expression_data_list_t expressions;
    mano_bot_preset_data_list_t presets;
    mano_string_list_t sprite_rels;
} mano_bot_character_data_t;

/// What one attempt to deliver a bot's utterance ended as.
typedef enum mano_bot_speak_outcome {
    MANO_BOT_SPEAK_DELIVERED = 0,
    MANO_BOT_SPEAK_NOT_PERCEIVED,
    MANO_BOT_SPEAK_COOLDOWN,
    MANO_BOT_SPEAK_BLOCKED,
} mano_bot_speak_outcome_t;

/// One computer player the room hosts.
typedef struct mano_server_bot {
    bool has_role_index;
    size_t role_index;
    uint64_t next_call_ticks;
    uint64_t call_started_ticks;
    uint64_t item_search_ready_ms;
    size_t voice_wait_count;
    size_t voice_wait_head;
    uint64_t voice_wait_after_ticks;
    void *chat;
    mano_bot_call_result_t *pending;
    char **expressions;
    size_t expressions_count;
    mano_bot_context_list_t context;
    mano_bot_message_list_t messages;
    char *character_id;
    char *character_name;
    char *persona;
    char *background;
    char *memo;
    mano_play_character_t character;
    mano_bot_character_data_t parsed;
    uint32_t player_id;
    uint32_t resource_peer;
    char *player_uuid;
    uint8_t status;
    uint8_t tone;
    uint32_t next_ordinal;
    uint32_t context_tokens;
    uint32_t cache_permille;
    uint32_t compression_failures;
    uint32_t folded_ordinal;
    int32_t pending_move_scene;
    uint32_t pending_move_utterance;
    bool pending_move;
    mano_bot_voice_wait_t voice_waits[MANO_BOT_VOICE_WAIT_LIMIT];
    mano_message_player_t info;
    bool parsed_valid;
    bool call_running;
    bool compress_next;
    uint8_t color[3];
    uint8_t parsed_hash[MANO_HASH_SIZE];
} mano_server_bot_t;

typedef struct mano_server_bot_list {
    mano_server_bot_t *items;
    size_t count;
    size_t capacity;
} mano_server_bot_list_t;

/// One presence an item target search can name.
typedef struct mano_bot_presence {
    uint32_t id;
    char *name;
    uint8_t gender;
    bool perceives;
    bool has_scene;
    int32_t scene;
} mano_bot_presence_t;

typedef struct mano_bot_presence_list {
    mano_bot_presence_t *items;
    size_t count;
    size_t capacity;
} mano_bot_presence_list_t;

/// One resolved speech act of a bot reply.
typedef struct mano_bot_reply_speech {
    char *text;
    bool has_scene;
    int32_t scene;
    uint8_t tone;
    bool voiced;
    bool has_preset;
    size_t preset_index;
} mano_bot_reply_speech_t;

/// Releases every owned text and list in `bot`.
void mano_server_bot_destroy(mano_server_bot_t *bot);

/// Releases a bot reply speech.
void mano_bot_reply_speech_destroy(mano_bot_reply_speech_t *speech);

/// Releases a presence list.
void mano_bot_presence_list_destroy(mano_bot_presence_list_t *list);

#endif // MANO_GAME_NET_SERVER_BOTS_TYPES_H
