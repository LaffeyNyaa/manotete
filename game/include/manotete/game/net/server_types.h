#ifndef MANO_GAME_NET_SERVER_TYPES_H
#define MANO_GAME_NET_SERVER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/network/stack.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/protocol_wire_types.h"
#include "manotete/game/net/server_limits.h"

/// One catalog row the room publishes to every client.
typedef struct mano_server_catalog_entry {
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t size;
    uint32_t owner;
    uint32_t provider;
    uint8_t kind;
    char rel[MANO_NET_REL_CAPACITY];
} mano_server_catalog_entry_t;

typedef struct mano_server_catalog_list {
    mano_server_catalog_entry_t *items;
    size_t count;
    size_t capacity;
} mano_server_catalog_list_t;

/// One content-addressed resource the room holds or is awaiting from a peer.
/// `incoming` is bounded by the global upload budget and released with the
/// resource; `path` is a cached file path when available.
typedef struct mano_server_resource {
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t size;
    char rel[MANO_NET_REL_CAPACITY];
    char path[1024];
    bool available;
    uint64_t check_ticks;
    uint32_t check_delay_ms;
    uint32_t uploading_peer;
    bool announced;
    uint8_t *incoming;
    size_t incoming_count;
    size_t incoming_capacity;
    uint32_t incoming_chunks;
    uint32_t incoming_chunk_count;
    size_t incoming_accounted;
} mano_server_resource_t;

typedef struct mano_server_resource_list {
    mano_server_resource_t *items;
    size_t count;
    size_t capacity;
} mano_server_resource_list_t;

/// One file the room streams to a peer, chunk by chunk from its cached path.
typedef struct mano_server_transfer {
    uint8_t hash[MANO_HASH_SIZE];
    char path[1024];
    uint32_t size;
    uint32_t index;
    uint32_t chunk_count;
} mano_server_transfer_t;

typedef struct mano_server_transfer_list {
    mano_server_transfer_t *items;
    size_t count;
    size_t capacity;
} mano_server_transfer_list_t;

/// One transfer remembered for the repeated-need grace window.
typedef struct mano_server_sent_transfer {
    uint8_t hash[MANO_HASH_SIZE];
    uint64_t ticks;
} mano_server_sent_transfer_t;

/// One disk read in flight, verifying that a cached file still hashes to the
/// requested digest before its bytes are streamed.
typedef struct mano_resource_read {
    uint32_t peer;
    uint8_t hash[MANO_HASH_SIZE];
    uint8_t actual[MANO_HASH_SIZE];
    char rel[MANO_NET_REL_CAPACITY];
    char path[1024];
    uint32_t size;
    bool matched;
} mano_resource_read_t;

typedef struct mano_resource_read_list {
    mano_resource_read_t *items;
    size_t count;
    size_t capacity;
} mano_resource_read_list_t;

/// One retained history line of a unique role.
typedef struct mano_server_history_line {
    char name[MANO_NET_NAME_CAPACITY];
    char text[MANO_NET_CHAT_CAPACITY];
    uint8_t color[3];
    bool bot;
    bool voiced;
    bool preset_voiced;
} mano_server_history_line_t;

typedef struct mano_server_history_list {
    mano_server_history_line_t *items;
    size_t count;
    size_t capacity;
} mano_server_history_list_t;

/// One host-library character file hashed on a worker before publishing.
typedef struct mano_bot_publish_file {
    uint8_t kind;
    char rel[MANO_NET_REL_CAPACITY];
    char path[1024];
    uint32_t size;
    uint8_t digest[MANO_HASH_SIZE];
    bool ok;
} mano_bot_publish_file_t;

typedef struct mano_bot_publish_file_list {
    mano_bot_publish_file_t *items;
    size_t count;
    size_t capacity;
} mano_bot_publish_file_list_t;

/// One local file published from the host's data directory.
typedef struct mano_local_publish_result {
    uint8_t kind;
    char rel[MANO_NET_REL_CAPACITY];
    char path[1024];
    uint32_t size;
    uint8_t digest[MANO_HASH_SIZE];
    bool owned;
    bool ok;
} mano_local_publish_result_t;

/// One playable role the room provides, with its retained history.
typedef struct mano_server_role {
    char character_id[MANO_NET_ID_CAPACITY];
    char name[MANO_NET_NAME_CAPACITY];
    uint8_t color[3];
    uint8_t preview[MANO_HASH_SIZE];
    bool has_preview;
    bool unique;
    uint32_t holder;
    uint32_t virtual_id;
    mano_message_player_t info;
    mano_server_history_list_t history;
} mano_server_role_t;

typedef struct mano_server_role_list {
    mano_server_role_t *items;
    size_t count;
    size_t capacity;
} mano_server_role_list_t;

/// One paced preset voice the room is broadcasting.
typedef struct mano_preset_voice {
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
    uint32_t utterance;
    uint32_t sample_rate;
    int16_t *samples;
    size_t sample_count;
    size_t next_frame;
    uint64_t next_ticks;
} mano_preset_voice_t;

typedef struct mano_preset_voice_list {
    mano_preset_voice_t *items;
    size_t count;
    size_t capacity;
} mano_preset_voice_list_t;

/// One broadcast voice stream as the bot scheduler observes it.
typedef struct mano_server_voice_stream {
    uint32_t utterance;
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
    uint64_t started_ticks;
    uint64_t last_chunk_ticks;
    uint64_t projected_end_ticks;
    uint64_t finished_ticks;
    bool chunk_seen;
    bool terminal_seen;
} mano_server_voice_stream_t;

typedef struct mano_server_voice_stream_list {
    mano_server_voice_stream_t *items;
    size_t count;
    size_t capacity;
} mano_server_voice_stream_list_t;

/// The wait status of one client measured against its own progress and the
/// room.
typedef struct mano_accept_view {
    mano_accept_wait_t reason;
    uint32_t player;
    uint32_t missing;
} mano_accept_view_t;

/// What an attempt to become a room member ended as.
typedef enum mano_join_admission {
    MANO_JOIN_ADMISSION_JOINED = 0,
    MANO_JOIN_ADMISSION_ALREADY_MEMBER,
    MANO_JOIN_ADMISSION_FULL,
} mano_join_admission_t;

/// Which stage of the shared utterance pipeline stopped an utterance.
typedef enum mano_chat_pipeline {
    MANO_CHAT_PIPELINE_PUBLISHED = 0,
    MANO_CHAT_PIPELINE_COOLDOWN,
    MANO_CHAT_PIPELINE_BLOCKED,
} mano_chat_pipeline_t;

/// Which utterance's stream one call speaks about.
typedef struct mano_voice_stream_id {
    uint32_t utterance;
    uint32_t speaker;
    bool has_scene;
    int32_t scene;
} mano_voice_stream_id_t;

/// The audio shape of one arriving voice chunk.
typedef struct mano_voice_chunk_shape {
    uint32_t sample_rate;
    uint32_t frame_count;
    bool last;
} mano_voice_chunk_shape_t;

/// A counted list of owned NUL-terminated strings.
typedef struct mano_string_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_string_list_t;

/// A counted list of uint32 values.
typedef struct mano_uint32_list {
    uint32_t *items;
    size_t count;
    size_t capacity;
} mano_uint32_list_t;

/// One presence an item give or show may name.
typedef struct mano_item_actor {
    uint32_t id;
    char name[MANO_NET_NAME_CAPACITY];
    char character_name[MANO_NET_NAME_CAPACITY];
    char uuid[MANO_NET_ID_CAPACITY];
    uint32_t resource_owner;
    bool bot;
    bool observer;
} mano_item_actor_t;

typedef struct mano_item_actor_list {
    mano_item_actor_t *items;
    size_t count;
    size_t capacity;
} mano_item_actor_list_t;

/// One target of an item action: a scene floor or a presence's backpack.
typedef struct mano_item_target {
    bool is_player;
    uint32_t player_id;
    int32_t scene;
    char character_id[MANO_NET_ID_CAPACITY];
    char name[MANO_NET_NAME_CAPACITY];
} mano_item_target_t;

/// One give request queued while the server resolves the receiver.
typedef struct mano_item_give_request {
    uint32_t actor;
    uint32_t item;
    uint32_t target;
} mano_item_give_request_t;

/// One connected peer as the host tracks it, from the first silent socket to a
/// participating player. `net_peer` is borrowed from the reliable UDP stack
/// for the connection's lifetime.
typedef struct mano_server_peer {
    uint32_t id;
    bool hello;
    uint64_t connected_ticks;
    char player_uuid[MANO_NET_ID_CAPACITY];
    bool joined;
    bool entered;
    bool ready;
    bool ingame;
    bool admin;
    bool observer;
    bool manifest_done;
    bool uploads_complete;
    uint32_t missing;
    uint32_t catalog_state_seq;
    uint64_t ping_sent;
    uint32_t ping_token;
    uint64_t disconnect_at;
    uint64_t state_change_ticks;
    uint64_t item_search_ready_ms;
    uint32_t admin_attempts;
    uint64_t admin_next_try_ticks;
    uint64_t offer_ticks;
    size_t offer_credit;
    bool wait_sent;
    mano_accept_wait_t wait_reason;
    uint32_t wait_player;
    uint32_t wait_missing;
    bool room_snapshot_due;
    mano_message_player_t info;
    mano_server_transfer_list_t transfers;
    mano_server_sent_transfer_t recent_transfers[MANO_MAX_PLAYERS];
    uint8_t recent_transfer_cursor;
    bool uploading;
    uint8_t uploading_hash[MANO_HASH_SIZE];
    uint64_t upload_ticks;
    uint64_t upload_progress_ticks;
    uint8_t pending_hash[MANO_HASH_SIZE];
    mano_net_peer_t *net_peer;
} mano_server_peer_t;

typedef struct mano_server_peer_list {
    mano_server_peer_t *items;
    size_t count;
    size_t capacity;
} mano_server_peer_list_t;

#endif // MANO_GAME_NET_SERVER_TYPES_H
