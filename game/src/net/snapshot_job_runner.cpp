#include "manotete/game/net/snapshot_job_runner.h"

#include <exception>
#include <memory>
#include <mutex>
#include <utility>

#include "manotete/game/net/server_internal.h"

namespace manotete::game::net::detail {
void snapshot_job_runner::run(
    server_state *room, const script_snapshot_job &job,
    const std::shared_ptr<script_snapshot_result> &result) {
    try {
        *result = server_detail::run_snapshot_job(job);
    } catch (...) {
        *result = script_snapshot_result{};
        result->name = job.name;
        result->generation = job.generation;
        result->uploader = job.uploader;
        result->reason = script_error::StorageFailed;
    }

    try {
        const std::scoped_lock lock(room->script_snapshot_mutex());
        room->script_snapshot_done().push_back(std::move(*result));
    } catch (...) {
        [[maybe_unused]] const std::exception_ptr ignored =
            std::current_exception();
    }
}
} // namespace manotete::game::net::detail
