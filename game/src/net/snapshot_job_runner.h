#ifndef MANOTETE_GAME_NET_SNAPSHOT_JOB_RUNNER_H
#define MANOTETE_GAME_NET_SNAPSHOT_JOB_RUNNER_H

#include <memory>

#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_state.h"

namespace manotete::game::net::detail {
/// Runs one admin snapshot job on a worker thread, where nothing may escape:
/// a failed read is recorded as its own result and a failed handover simply
/// leaves the job pending for the next republish.
class snapshot_job_runner {
  public:
    /// Reads the archive of one snapshot job and queues its result back into
    /// the room.
    /// @param room The room the result is handed back to.
    /// @param job The snapshot job to read.
    /// @param result The shared result storage the worker fills.
    static void run(server_state *room, const script_snapshot_job &job,
                    const std::shared_ptr<script_snapshot_result> &result);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_SNAPSHOT_JOB_RUNNER_H
