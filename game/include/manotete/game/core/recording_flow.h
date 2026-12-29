#ifndef MANO_GAME_CORE_RECORDING_FLOW_H
#define MANO_GAME_CORE_RECORDING_FLOW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/core/hooks.h"

/// Owns the recording library, session recorder, playback and replay timeline
/// readouts. Library, recorder and playback handles are opaque to the core.
typedef struct mano_recording_flow mano_recording_flow_t;

/// Creates a flow using `hooks` and submitting background work to `tasks`.
mano_recording_flow_t *
mano_recording_flow_create(const mano_game_hooks_t *hooks,
                           mano_task_pool_t *tasks);

/// Releases the flow and its own state. NULL is a no-op.
void mano_recording_flow_destroy(mano_recording_flow_t *flow);

/// Starts playing one recording on the replay screen.
void mano_recording_flow_start_playback(mano_recording_flow_t *flow,
                                        const char *directory,
                                        size_t directory_size);

/// Leaves the replay screen, releasing its playback and room resources.
void mano_recording_flow_stop_playback(mano_recording_flow_t *flow);

/// Jumps the replay timeline; playback prepares the new state on a worker.
void mano_recording_flow_request_seek(mano_recording_flow_t *flow,
                                      double seconds);

void mano_recording_flow_toggle_pause(mano_recording_flow_t *flow);

/// Starts recording the session the game plays, once it entered the room.
void mano_recording_flow_begin_session_recording(mano_recording_flow_t *flow);

/// Explicitly saves the current recording when the game is left.
void mano_recording_flow_end_session_recording(mano_recording_flow_t *flow);

/// Advances recording, playback and menu background work.
void mano_recording_flow_update(mano_recording_flow_t *flow);

/// Finishes the recorder and drops playback before pools are joined.
void mano_recording_flow_shutdown(mano_recording_flow_t *flow);

/// Sets the recordings root used for background pruning.
void mano_recording_flow_set_root(mano_recording_flow_t *flow, const char *root,
                                  size_t root_size);

/// Rebinds the worker pool after the game creates its pools.
void mano_recording_flow_set_tasks(mano_recording_flow_t *flow,
                                   mano_task_pool_t *tasks);

void *mano_recording_flow_library(const mano_recording_flow_t *flow);

void mano_recording_flow_set_library(mano_recording_flow_t *flow,
                                     void *library);

void *mano_recording_flow_recorder(const mano_recording_flow_t *flow);

void mano_recording_flow_set_recorder(mano_recording_flow_t *flow,
                                      void *recorder);

void *mano_recording_flow_playback(const mano_recording_flow_t *flow);

double mano_recording_flow_play_position(const mano_recording_flow_t *flow);

void mano_recording_flow_set_play_position(mano_recording_flow_t *flow,
                                           double value);

double mano_recording_flow_play_duration(const mano_recording_flow_t *flow);

void mano_recording_flow_set_play_duration(mano_recording_flow_t *flow,
                                           double value);

bool mano_recording_flow_play_loading(const mano_recording_flow_t *flow);

void mano_recording_flow_set_play_loading(mano_recording_flow_t *flow,
                                          bool value);

bool mano_recording_flow_play_failed(const mano_recording_flow_t *flow);

void mano_recording_flow_set_play_failed(mano_recording_flow_t *flow,
                                         bool value);

bool mano_recording_flow_play_paused(const mano_recording_flow_t *flow);

void mano_recording_flow_set_play_paused(mano_recording_flow_t *flow,
                                         bool value);

bool mano_recording_flow_play_seeking(const mano_recording_flow_t *flow);

void mano_recording_flow_set_play_seeking(mano_recording_flow_t *flow,
                                          bool value);

size_t
mano_recording_flow_recording_export_index(const mano_recording_flow_t *flow);

void mano_recording_flow_set_recording_export_index(mano_recording_flow_t *flow,
                                                    size_t value);

#endif // MANO_GAME_CORE_RECORDING_FLOW_H
