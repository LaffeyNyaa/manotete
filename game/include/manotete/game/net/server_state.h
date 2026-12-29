#ifndef MANO_GAME_NET_SERVER_STATE_H
#define MANO_GAME_NET_SERVER_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/item/item_types.h"
#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/protocol_wire_types.h"
#include "manotete/game/net/script_host_types.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/play/room_types.h"

/// One connected peer as the host tracks it, from the first silent socket to a
/// participating player. `enet_peer` is borrowed from ENet for the connection's
/// lifetime.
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
    void *enet_peer;
} mano_server_peer_t;

typedef struct mano_server_peer_list {
    mano_server_peer_t *items;
    size_t count;
    size_t capacity;
} mano_server_peer_list_t;

/// Aggregate host-side state owned by the server and borrowed by its
/// components. Every text and list member is released by the owning server.
typedef struct mano_server_data {
    mano_play_room_t *room;
    char room_name[MANO_NET_NAME_CAPACITY];
    char map_id[MANO_NET_ID_CAPACITY];
    char map_name[MANO_NET_NAME_CAPACITY];
    uint32_t capacity;
    char admin_password[MANO_NET_PASSWORD_CAPACITY];
    uint64_t cooldown_until[MANO_MAX_SCENES];
    uint16_t port;
    bool voice_synthesis;
    bool voice_translation;
    bool voice_online;
    bool voice_fish;
    bool voice_tone;
    bool mt_online;
    bool bots_allowed;
    bool host_characters;
    bool host_roles;
    uint8_t voice_backend;
    size_t map_index;
    uint32_t global_music_index;
    uint32_t next_peer_id;
    uint32_t catalog_seq;
    uint64_t ticks;
    uint64_t last_memory_log;
    uint64_t last_accept_log;
    uint64_t last_reclaim;
    uint64_t last_refresh;
    uint64_t last_broadcast;
    uint64_t boot_digests_ready;
    size_t upload_used;
    size_t reads_in_flight;
    bool room_open;
    bool broadcast_pending;
    bool refresh_pending;
    bool started;
    char *thumbnail_path;
    uint8_t thumbnail_hash[MANO_HASH_SIZE];
    bool has_thumbnail_hash;
    char **music_paths;
    size_t music_count;
    char **script_teleport_scenes;
    size_t script_teleport_scenes_count;
    mano_server_peer_list_t peers;
    mano_server_catalog_list_t catalog;
    mano_server_resource_list_t resources;
    mano_server_role_list_t roles;
    mano_server_history_list_t history;
    mano_server_voice_stream_list_t voice_streams;
    mano_resource_read_list_t reads;
    mano_item_definition_list_t items;
    mano_item_definition_list_t pending_items;
    uint32_t *pending_confirmed;
    size_t pending_confirmed_count;
    uint32_t item_generation;
    uint32_t item_next_id;
    uint32_t pending_item_generation;
    uint64_t pending_item_ticks;
    uint32_t pending_admin;
    uint8_t pending_action;
    uint32_t pending_item_id;
    bool pending_active;
    bool item_loaded;
    mano_byte_list_t committed_packet;
    uint32_t committed_packet_generation;
    bool committed_packet_valid;
    uint32_t *last_scene_ids;
    int32_t *last_scenes;
    size_t last_scene_count;
    uint64_t rng_state;
    void *bots;
    void *scripts;
    void *voice;
    void *packet_io;
    uint32_t script_generation;
    uint32_t snapshot_generation;
    uint32_t script_list_seq;
    mano_server_script_list_t script_rows;
    mano_server_script_playback_t playback;
    bool playback_active;
} mano_server_data_t;

/// The host's authoritative room state. Owns its ENet host and all resources,
/// catalog rows, peers and item definitions; exposes its POD state through
/// `mano_server_state_data`.
typedef struct mano_server_state mano_server_state_t;

/// Creates the host state for `data`; returns NULL on allocation failure.
mano_server_state_t *mano_server_state_create(mano_server_data_t *data);

/// Closes the ENet host and releases owned buffers.
void mano_server_state_destroy(mano_server_state_t *state);

/// @return The borrowed aggregate data, or NULL.
mano_server_data_t *mano_server_state_data(mano_server_state_t *state);

/// @return The ENet host, or NULL when no host is bound.
void *mano_server_state_host(mano_server_state_t *state);

/// Binds the ENet server host on `port`; returns OK or an error status.
mano_status_t mano_server_state_bind(mano_server_state_t *state, uint16_t port);

/// Polls ENet, advances all server work and services queued packets.
void mano_server_state_update(mano_server_state_t *state);

/// Handles one decoded protocol message from `peer`.
void mano_server_state_receive(mano_server_state_t *state, uint32_t peer_id,
                               uint32_t type, const void *data, size_t size);

/// Sends one protocol message to a peer, or broadcasts when `peer_id` is zero.
void mano_server_state_send(mano_server_state_t *state, uint32_t peer_id,
                            uint32_t type, const void *data, size_t size,
                            bool reliable);

/// Opens or closes the room lifecycle.
void mano_server_state_open_room(mano_server_state_t *state);

void mano_server_state_close_room(mano_server_state_t *state,
                                  const char *reason, size_t reason_size);

/// Called when a peer connects or disconnects.
void mano_server_state_client_connected(mano_server_state_t *state,
                                        uint32_t peer_id, void *enet_peer);

void mano_server_state_client_disconnected(mano_server_state_t *state,
                                           uint32_t peer_id);

#endif // MANO_GAME_NET_SERVER_STATE_H
