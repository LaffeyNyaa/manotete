#ifndef MANO_GAME_NET_SERVER_STATE_H
#define MANO_GAME_NET_SERVER_STATE_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/stack.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/protocol_wire_types.h"
#include "manotete/game/net/script_host_types.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/play/room_types.h"

/// Probe result sentinel for a length probe still running.
#define MANO_MUSIC_PROBE_OPEN UINT32_MAX

/// Preset decode handoff sentinels: the slot while a decode runs and the
/// value that marks a failed one.
#define MANO_PRESET_DECODE_OPEN UINT32_MAX
#define MANO_PRESET_DECODE_FAIL ((uintptr_t)1)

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
    /// Peer id of the host's own loopback client; the only peer admitted
    /// while the room is still closed.
    uint32_t local_peer;
    uint32_t catalog_seq;
    uint64_t ticks;
    uint64_t last_memory_log;
    uint64_t last_accept_log;
    uint64_t last_reclaim;
    uint64_t last_refresh;
    uint64_t ping_ticks;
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
    /// Content-addressed cache the room reads uploaded files from and writes
    /// verified uploads into.
    void *upload_cache;
    uint32_t script_generation;
    uint32_t snapshot_generation;
    uint32_t script_list_seq;
    mano_server_script_list_t script_rows;
    mano_server_script_playback_t playback;
    bool playback_active;
    /// Global-music clock: probed track length and when it started, so the
    /// playlist advances on real durations rather than a fixed interval.
    uint64_t music_length_ms;
    uint64_t music_started_ticks;
    /// Monotonic token matching one in-flight length probe; the probe that
    /// answers with a stale token is ignored.
    _Atomic uint32_t music_probe_token;
    /// Pending probe result: MANO_MUSIC_PROBE_OPEN while running, 0 on
    /// failure, otherwise the track length in milliseconds.
    _Atomic uint32_t music_probe_result;
    /// Global music is paused for a script playback; its ordinal comes back
    /// when the playback ends.
    bool music_paused;
    /// Recorded preset voices the room is pacing to the peers; only the
    /// server update thread walks the list.
    mano_preset_voice_list_t preset_voices;
    /// Next utterance id a preset voice takes, inside the reserved range.
    uint32_t preset_utterance;
    /// Handoff slot the decode worker fills: MANO_PRESET_DECODE_OPEN while
    /// running, MANO_PRESET_DECODE_FAIL on failure, otherwise the malloc'ed
    /// int16 sample block the update thread owns after reading.
    _Atomic uintptr_t preset_decoded_samples;
    /// Sample rate and count the worker handed in with the sample block.
    _Atomic uint32_t preset_decoded_rate;
    _Atomic uint32_t preset_decoded_count;
    /// Monotonic token matching one in-flight decode; the decode that
    /// answers with a stale token is ignored.
    _Atomic uint32_t preset_decode_token;
    uint32_t preset_decode_seq;
    /// The preset entry currently decoding, borrowed from `preset_voices`.
    mano_preset_voice_t *preset_decoding;
    /// Owning session context, borrowed for flattening scripts against the
    /// host's library; the server never releases it.
    void *owner;
} mano_server_data_t;

/// The host's authoritative room state. Owns its reliable UDP transport host
/// and all resources, catalog rows, peers and item definitions; exposes its
/// POD state through `mano_server_state_data`.
typedef struct mano_server_state mano_server_state_t;

/// Creates the host state for `data`; returns NULL on allocation failure.
mano_server_state_t *mano_server_state_create(mano_server_data_t *data);

/// Releases the reliable UDP transport host and owned buffers.
void mano_server_state_destroy(mano_server_state_t *state);

/// @return The borrowed aggregate data, or NULL.
mano_server_data_t *mano_server_state_data(mano_server_state_t *state);

/// @return The background probe pool, or NULL when probing is unavailable.
void *mano_server_state_probe_pool(mano_server_state_t *state);

/// Binds the reliable UDP server host on `port`; returns OK or an error
/// status.
mano_status_t mano_server_state_bind(mano_server_state_t *state, uint16_t port);

/// Polls the transport host, advances all server work and services queued
/// packets.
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
                                        uint32_t peer_id,
                                        mano_net_peer_t *net_peer);

void mano_server_state_client_disconnected(mano_server_state_t *state,
                                           uint32_t peer_id);

#endif // MANO_GAME_NET_SERVER_STATE_H
