#ifndef MANO_GAME_NET_SCRIPT_HOST_TYPES_H
#define MANO_GAME_NET_SCRIPT_HOST_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_script_types.h"

/// First utterance id a script voice takes, clear of both the synthesized and
/// the preset ranges.
#define MANO_SCRIPT_UTTERANCE_BASE 0xC0000000U
#define MANO_MAX_SCRIPTS 64U

/// One character a running script stage shows, resolved on the host.
typedef struct mano_server_script_actor {
    char *sprite;
    uint32_t position;
    bool humanoid;
} mano_server_script_actor_t;

typedef struct mano_server_script_actor_list {
    mano_server_script_actor_t *items;
    size_t count;
    size_t capacity;
} mano_server_script_actor_list_t;

/// One line of a running script, flattened from the host's script library.
typedef struct mano_server_script_line {
    char *background;
    char *name;
    uint8_t color[3];
    char *text;
    char *speech;
    char *voice;
    uint32_t music;
    mano_server_script_actor_list_t actors;
    uint32_t speaker;
    bool has_speaker;
    bool echo;
    uint8_t tone;
} mano_server_script_line_t;

typedef struct mano_server_script_line_list {
    mano_server_script_line_t *items;
    size_t count;
    size_t capacity;
} mano_server_script_line_list_t;

/// The playback the room runs: flattened lines and server-owned timing.
typedef struct mano_server_script_playback {
    bool active;
    char *name;
    mano_server_script_line_list_t lines;
    char **speaker_names;
    size_t speaker_count;
    size_t line;
    uint64_t next_line_ticks;
    uint32_t utterance;
    uint32_t voice_speaker;
    uint32_t voice_scene;
    uint32_t music;
    uint32_t resume_music;
    bool has_teleport_scene;
    int32_t teleport_scene;
} mano_server_script_playback_t;

/// One script the room holds.
typedef struct mano_server_script {
    char *name;
    uint32_t scenes;
    uint32_t lines;
    uint32_t pending;
    bool published;
    uint32_t generation;
    char *snapshot_rel;
    uint32_t uploader;
    char *script_id;
    char *rel_prefix;
    uint32_t publish_seq;
    uint64_t snapshot_ticks;
    bool preparing;
    bool uploaded;
    uint32_t *missing_peers;
    size_t missing_count;
    size_t missing_capacity;
} mano_server_script_t;

typedef struct mano_server_script_list {
    mano_server_script_t *items;
    size_t count;
    size_t capacity;
} mano_server_script_list_t;

/// One file of one script a worker hashes before publishing.
typedef struct mano_script_publish_file {
    uint8_t kind;
    char *rel;
    char *path;
    uint32_t size;
    uint8_t digest[MANO_HASH_SIZE];
    bool ok;
} mano_script_publish_file_t;

typedef struct mano_script_publish_file_list {
    mano_script_publish_file_t *items;
    size_t count;
    size_t capacity;
} mano_script_publish_file_list_t;

/// One admin snapshot waiting on a worker.
typedef struct mano_script_snapshot_job {
    char *name;
    uint32_t generation;
    uint32_t uploader;
    char *archive_path;
    char *root;
} mano_script_snapshot_job_t;

/// What one snapshot worker produced.
typedef struct mano_script_snapshot_result {
    char *name;
    uint32_t generation;
    uint32_t uploader;
    mano_script_error_t reason;
    char *script_id;
    uint32_t scenes;
    uint32_t lines;
    mano_script_publish_file_list_t files;
} mano_script_snapshot_result_t;

/// Releases strings and lists owned by a script playback.
void mano_server_script_playback_destroy(mano_server_script_playback_t *play);

/// Releases strings and lists owned by one script.
void mano_server_script_destroy(mano_server_script_t *script);

/// Releases strings and lists owned by a snapshot result.
void mano_script_snapshot_result_destroy(mano_script_snapshot_result_t *result);

/// Releases strings and lists owned by a snapshot job.
void mano_script_snapshot_job_destroy(mano_script_snapshot_job_t *job);

/// Releases strings and lists owned by a publish file list.
void mano_script_publish_file_list_destroy(
    mano_script_publish_file_list_t *files);

#endif // MANO_GAME_NET_SCRIPT_HOST_TYPES_H
