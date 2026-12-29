#ifndef MANO_GAME_NET_SNAPSHOT_JOB_RUNNER_H
#define MANO_GAME_NET_SNAPSHOT_JOB_RUNNER_H

#include "manotete/game/net/script_host_types.h"

/// Reads one admin snapshot archive on a worker thread and produces its
/// publish files or a refusal reason; nothing may escape the worker.
/// @param job Borrowed snapshot job naming the archive and extraction root.
/// @param result Receives the outcome; release with
/// `mano_script_snapshot_result_destroy`.
void mano_snapshot_run_job(const mano_script_snapshot_job_t *job,
                           mano_script_snapshot_result_t *result);

#endif // MANO_GAME_NET_SNAPSHOT_JOB_RUNNER_H
