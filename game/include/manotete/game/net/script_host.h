#ifndef MANO_GAME_NET_SCRIPT_HOST_H
#define MANO_GAME_NET_SCRIPT_HOST_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/script_host_types.h"
#include "manotete/game/net/server_state.h"

/// Reads one admin snapshot archive, verifies its manifest, extracts it below
/// `job.root` and derives the files the room has to catalog. The caller
/// releases `result` with `mano_script_snapshot_result_destroy`.
mano_script_snapshot_result_t
mano_run_snapshot_job(const mano_script_snapshot_job_t *job);

/// @return Borrowed playback of `state`, or NULL when idle.
mano_server_script_playback_t *
mano_script_host_playback(mano_server_state_t *state);

/// Releases `state`'s script playback and all its strings.
void mano_script_host_stop(mano_server_state_t *state);

/// Resends the running playback's state and current line to a peer that
/// joined mid-script; a no-op when no playback runs.
void mano_server_script_send_state(mano_server_state_t *state,
                                   uint32_t peer_id);

/// Stages `name` from the host's own library and starts playback at `line_ms`.
/// @return OK, or an error status when the script cannot be staged.
mano_status_t mano_script_host_start(mano_server_state_t *state,
                                     const char *name, size_t name_size);

/// Adds a host-library script to `state` under `name`.
mano_status_t mano_script_host_add(mano_server_state_t *state, const char *name,
                                   size_t name_size, const char *script_id,
                                   size_t id_size, uint32_t scenes,
                                   uint32_t lines);

/// Removes `name` from `state`, stopping playback when it is the active script.
mano_status_t mano_script_host_remove(mano_server_state_t *state,
                                      const char *name, size_t name_size);

#endif // MANO_GAME_NET_SCRIPT_HOST_H
