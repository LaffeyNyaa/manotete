#ifndef MANO_GAME_NET_SESSION_CONTEXT_H
#define MANO_GAME_NET_SESSION_CONTEXT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/boot_digests_types.h"
#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/protocol_script_types.h"
#include "manotete/game/net/protocol_wire_types.h"
#include "manotete/game/net/roles_types.h"
#include "manotete/game/play/room_types.h"

/// Stage of a live network session. `Serving` marks a host whose room is up
/// although this machine never joined it as a player.
typedef enum mano_session_stage {
    MANO_SESSION_STAGE_IDLE = 0,
    MANO_SESSION_STAGE_CONNECTING,
    MANO_SESSION_STAGE_PREVIEW,
    MANO_SESSION_STAGE_LOADING,
    MANO_SESSION_STAGE_PLAYING,
    MANO_SESSION_STAGE_CLOSED,
    MANO_SESSION_STAGE_SERVING,
} mano_session_stage_t;

/// Steps the host walks through to bring the room up without blocking a frame.
typedef enum mano_session_boot_step {
    MANO_SESSION_BOOT_BIND_SERVER = 0,
    MANO_SESSION_BOOT_PREPARE_ROLES,
    MANO_SESSION_BOOT_CONNECT,
    MANO_SESSION_BOOT_WAIT_READY,
    MANO_SESSION_BOOT_VOICE_CLONE,
    MANO_SESSION_BOOT_DONE,
} mano_session_boot_step_t;

/// Loading sub-phase shown on the client's loading screen.
typedef enum mano_session_loading_phase {
    MANO_SESSION_LOADING_START_SERVER = 0,
    MANO_SESSION_LOADING_SYNC,
    MANO_SESSION_LOADING_LOAD,
    MANO_SESSION_LOADING_VOICE_CLONE,
    MANO_SESSION_LOADING_WAIT,
} mano_session_loading_phase_t;

/// Configuration used when opening a session.
typedef struct mano_session_config {
    bool host;
    bool serve_only;
    char room_name[MANO_NET_NAME_CAPACITY];
    int capacity;
    char admin_password[MANO_NET_PASSWORD_CAPACITY];
    uint16_t port;
    bool voice_synthesis;
    bool voice_translation;
    uint8_t voice_backend;
    bool host_roles;
    bool bots;
    char bots_provider[128];
    char bots_model[128];
    char bots_key[256];
    size_t map_index;
    char join_host[MANO_NET_NAME_CAPACITY];
    uint16_t join_port;
} mano_session_config_t;

/// A resource file this machine owns and can offer to the room.
typedef struct mano_owned_resource {
    uint8_t hash[MANO_HASH_SIZE];
    char *rel;
    char *path;
    uint8_t kind;
    uint32_t owner;
    uint32_t size;
} mano_owned_resource_t;

typedef struct mano_owned_resource_list {
    mano_owned_resource_t *items;
    size_t count;
    size_t capacity;
} mano_owned_resource_list_t;

/// A resource queued for background hashing and offering.
typedef struct mano_offer_job {
    char *rel;
    char *path;
    uint8_t kind;
    uint32_t owner;
    bool ok;
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t size;
} mano_offer_job_t;

typedef struct mano_offer_job_list {
    mano_offer_job_t *items;
    size_t count;
    size_t capacity;
} mano_offer_job_list_t;

/// A resource file read and re-verified before answering an upload request.
typedef struct mano_upload_job {
    char *rel;
    char *path;
    uint8_t kind;
    uint32_t owner;
    uint8_t requested[MANO_HASH_SIZE];
    uint8_t digest[MANO_HASH_SIZE];
    uint8_t *data;
    size_t size;
    bool read;
} mano_upload_job_t;

typedef struct mano_upload_job_list {
    mano_upload_job_t *items;
    size_t count;
    size_t capacity;
} mano_upload_job_list_t;

/// One snapshot archive this machine packed and offered to the room.
typedef struct mano_pending_script_upload {
    char *name;
    char *rel;
    char *path;
    uint32_t scenes;
    uint32_t lines;
    bool active;
    bool offered;
} mano_pending_script_upload_t;

typedef struct mano_pending_script_upload_list {
    mano_pending_script_upload_t *items;
    size_t count;
    size_t capacity;
} mano_pending_script_upload_list_t;

/// Worker result while packing a self-contained room snapshot.
typedef struct mano_script_build_job {
    char *name;
    char *rel;
    char *path;
    uint8_t status;
    char *detail;
} mano_script_build_job_t;

/// One item image being normalized on a worker before upload offering.
typedef struct mano_item_image_job {
    char *source;
    char *path;
    bool ok;
    uint8_t hash[MANO_ITEM_HASH_SIZE];
    uint32_t size;
} mano_item_image_job_t;

/// A ResourceNeed unanswered by the server, kept with its request time.
typedef struct mano_pending_download {
    uint8_t hash[MANO_HASH_SIZE];
    uint64_t requested_ticks;
    uint64_t first_requested_ticks;
    bool stall_warned;
} mano_pending_download_t;

typedef struct mano_pending_download_list {
    mano_pending_download_t *items;
    size_t count;
    size_t capacity;
} mano_pending_download_list_t;

/// One computer player listed in the admin window.
typedef struct mano_bot_info {
    uint32_t player_id;
    uint8_t status;
    uint32_t context_tokens;
    uint32_t cache_permille;
    char *character_name;
    bool log_complete;
} mano_bot_info_t;

typedef struct mano_bot_info_list {
    mano_bot_info_t *items;
    size_t count;
    size_t capacity;
} mano_bot_info_list_t;

/// One conversation line of a computer player.
typedef struct mano_bot_log_entry {
    uint32_t player_id;
    uint32_t ordinal;
    uint8_t kind;
    char *speaker;
    char *text;
} mano_bot_log_entry_t;

typedef struct mano_bot_log_list {
    mano_bot_log_entry_t *items;
    size_t count;
    size_t capacity;
} mano_bot_log_list_t;

/// Float PCM of one received utterance, replayable from history.
typedef struct mano_retained_voice {
    uint32_t utterance;
    int sample_rate;
    bool complete;
    bool capped;
    float *samples;
    size_t sample_count;
} mano_retained_voice_t;

typedef struct mano_retained_voice_list {
    mano_retained_voice_t *items;
    size_t count;
    size_t capacity;
} mano_retained_voice_list_t;

/// Plain C data block shared by the live session and its components. The
/// session owns every text and list member; components borrow them for a call.
typedef struct mano_session_context {
    mano_play_room_t *room;
    void *game;
    void *server_host;
    void *client_host;
    void *server;
    void *resources;
    void *voice;
    void *hashes;
    void *library;
    uint64_t connect_started;
    size_t boot_hash_total;
    size_t boot_hash_done;
    size_t resolved_entries;
    size_t mirror_entries;
    uint64_t mirror_ticks;
    uint64_t voice_started;
    uint64_t voice_play_started;
    uint32_t voice_playing_utterance;
    size_t retained_voice_size;
    uint64_t ticks;
    uint64_t last_ticks;
    mano_cooldown_list_t cooldowns;
    uint64_t speed_ticks;
    uint64_t speed_received_bytes;
    uint64_t speed_sent_bytes;
    uint64_t chat_sent_ticks;
    uint64_t script_feedback_seq;
    char *script_feedback_key;
    char *script_playing_name;
    bool script_playing;
    char **script_library;
    size_t script_library_count;
    mano_message_script_entry_t *room_scripts;
    size_t room_scripts_count;
    char **script_teleport_scenes;
    size_t script_teleport_scenes_count;
    char *boot_error;
    char **boot_hash_paths;
    size_t boot_hash_count;
    char **voice_prep_paths;
    size_t voice_prep_count;
    mano_owned_resource_list_t owned;
    mano_offer_job_list_t offer_done;
    mano_upload_job_list_t upload_done;
    mano_pending_download_list_t pending_downloads;
    mano_bot_info_list_t bots;
    mano_bot_log_list_t bot_log;
    mano_pending_script_upload_list_t pending_script_uploads;
    mano_retained_voice_list_t retained_voices;
    char *bot_offer_pending;
    uint32_t item_generation;
    uint32_t pending_item_generation;
    uint32_t item_confirmed_generation;
    uint64_t item_feedback_seq;
    char *item_feedback_key;
    uint8_t item_feedback_action;
    uint32_t item_feedback_item;
    size_t item_image_in_flight;
    uint8_t item_image_result_kind;
    char *item_image_result_path;
    uint8_t item_image_result_hash[MANO_ITEM_HASH_SIZE];
    uint32_t item_image_result_size;
    uint64_t item_image_result_seq;
    bool item_image_pending;
    bool item_sync_pending;
    bool item_feedback_ok;
    char *admin_password;
    char *bots_provider;
    char *bots_model;
    char *bots_key;
    char *thumbnail_path;
    char *join_host;
    char *loading_title;
    char *loading_detail;
    char *loading_sync_detail;
    char *loading_error;
    char *error;
    char *item_image_source_path;
    bool item_image_source_ok;
    uint8_t item_image_source_hash[MANO_ITEM_HASH_SIZE];
    uint32_t item_image_source_size;
    mano_boot_digests_t digests;
    mano_playable_role_t claim;
    uint8_t voice_backend;
    int32_t spawn_scene;
    uint32_t wait_player;
    uint32_t wait_missing;
    uint32_t offers_sent;
    uint32_t last_reported_missing;
    uint32_t global_music_index;
    uint8_t *upload_data;
    size_t upload_data_size;
    uint32_t upload_index;
    uint32_t upload_chunk_count;
    float progress_shown;
    float progress_target;
    float delta_time;
    float sync_speed;
    uint32_t load_task;
    uint32_t load_tasks;
    uint16_t listen_port;
    uint16_t join_port;
    uint8_t item_image_upload_kind;
    uint8_t item_admin_result_action;
    uint8_t item_admin_result_reason;
    uint32_t item_admin_result_id;
    bool item_admin_result_ok;
    bool host;
    bool serve_only;
    bool server_started;
    bool client_connected;
    bool library_resolved;
    bool host_characters;
    bool host_roles;
    bool bots_allowed;
    bool bots_enabled;
    bool claim_requested;
    bool observer_requested;
    bool has_thumbnail_hash;
    bool thumbnail_warned;
    bool welcome_received;
    bool joined;
    bool join_sent;
    bool catalog_complete;
    bool claim_sent;
    bool uploads_done;
    bool ready_sent;
    bool enter_accepted;
    bool wait_status_received;
    bool manifest_sent;
    bool manifest_started;
    bool map_offered;
    bool character_offered;
    bool prepared_offered;
    bool item_list_requested;
    bool item_pending_active;
    bool catalog_state_dirty;
    bool room_state_seen;
    bool upload_loading;
    bool chat_pending;
    bool bot_result_seen;
    uint8_t bot_result;
    uint8_t voice_gate;
    uint8_t voice_prep_done;
    uint8_t voice_prep_total;
    uint8_t stage;
    uint8_t boot;
    uint8_t loading_step;
    uint8_t waiting_reason;
    uint8_t thumbnail_hash[MANO_HASH_SIZE];
    uint8_t upload_hash[MANO_HASH_SIZE];
    mano_message_room_state_t last_room_state;
} mano_session_context_t;

/// Initializes `context` to an empty session data block.
void mano_session_context_init(mano_session_context_t *context);

/// Releases every owned text, list and nested resource in `context`.
void mano_session_context_destroy(mano_session_context_t *context);

#endif // MANO_GAME_NET_SESSION_CONTEXT_H
