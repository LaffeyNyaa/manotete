#ifndef MANO_GAME_RECORDING_PLAYBACK_DERIVE_H
#define MANO_GAME_RECORDING_PLAYBACK_DERIVE_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <threads.h>

#include "manotete/game/recording/playback_derive_types.h"

/// The mailbox value meaning "no camera scene yet".
#define MANO_REPLAY_CAMERA_NONE (-1)

/// What the derivation workers deposit and the main thread collects.
typedef struct mano_replay_derive_sink {
    mtx_t mutex;
    mano_replay_derive_result_list_t results;
    atomic_int camera;
} mano_replay_derive_sink_t;

/// Creates a sink; NULL on allocation failure.
mano_replay_derive_sink_t *mano_replay_derive_sink_create(void);

/// Releases the sink and every queued result; NULL is a no-op.
void mano_replay_derive_sink_destroy(mano_replay_derive_sink_t *sink);

/// Releases one derive result's owned fields and resets it; NULL is a no-op.
void mano_replay_derive_result_destroy(mano_replay_derive_result_t *result);

/// Releases every result in `list` and its item block; NULL is a no-op.
void mano_replay_derive_result_list_destroy(
    mano_replay_derive_result_list_t *list);

/// Deposits one result on the sink, transferring ownership.
void mano_replay_derive_sink_push(mano_replay_derive_sink_t *sink,
                                  mano_replay_derive_result_t *result);

/// Removes every finished result from `sink`, replacing `out`.
void mano_replay_derive_sink_take(mano_replay_derive_sink_t *sink,
                                  mano_replay_derive_result_list_t *out);

/// Reads the manifest and every definition, then derives the room at the
/// recording start. Runs on a worker thread.
void mano_playback_derive_load(const mano_replay_derive_sink_t *sink,
                               const char *directory, size_t directory_size,
                               uint64_t history_revision_seed);

/// Re-derives the room of one recording at a target time and camera scene.
/// Runs on a worker thread; `source` is borrowed for the call.
void mano_playback_derive_derive(const mano_replay_derive_sink_t *sink,
                                 const mano_replay_source_t *source,
                                 const mano_derive_request_t *request);

/// True when the journal carries any music event.
bool mano_playback_derive_has_music_events(const mano_replay_source_t *source);

/// The manifest values shown in the window title bar; caller frees.
char *mano_playback_derive_compose_room_label(const mano_manifest_t *meta);

#endif // MANO_GAME_RECORDING_PLAYBACK_DERIVE_H
