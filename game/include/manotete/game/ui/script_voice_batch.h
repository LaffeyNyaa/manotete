#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_BATCH_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_BATCH_H

#include <atomic>
#include <cstddef>
#include <deque>
#include <memory>

#include "manotete/game/ui/script_voice_job.h"

namespace manotete::engine::core {
class task_pool;
} // namespace manotete::engine::core

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::data {
struct script_document;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;
} // namespace manotete::game::ui

namespace manotete::game::ui::detail {
/// The editor's voice batch as the screen drives it: it creates one job per
/// line, submits it to the network pool, and folds each finished job back into
/// its line. The worker itself lives in `script_voice_worker`.
class script_voice_batch {
  public:
    /// The batch state the game holds, or nullptr when no batch ever ran.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed batch state, or nullptr when none exists.
    static script_voice::job_manager *find(core::game &game);

    /// The batch state the game holds, created on first use.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed batch state owned by the game.
    /// @throws std::bad_alloc when the batch state is created.
    static script_voice::job_manager &state(core::game &game);

    /// The pool that runs voice work: every job calls the online speech API, so
    /// it belongs with the other network work instead of blocking the import
    /// pool on a socket.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed pool, or nullptr when none is available.
    static engine::core::task_pool *pool(const core::game &game);

    /// Captures one line as a job, resolving its voice paths and its speaker's
    /// plan before any worker touches it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param script Script whose line is captured.
    /// @param scene_index Zero-based scene index inside `script`.
    /// @param line_index Zero-based line index inside that scene.
    /// @param cancelled Flag the batch sets once it is abandoned.
    /// @return Job ready for submission.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::shared_ptr<script_voice::voice_job>
    make_job(core::game &game, const data::script_document &script,
             std::size_t scene_index, std::size_t line_index,
             const std::shared_ptr<std::atomic<bool>> &cancelled);

    /// Submits one job to the network pool, or fails it when the pool refuses.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable batch state the job joins.
    /// @param job Job to run.
    /// @throws std::bad_alloc when the pool allocates its work item.
    static void submit(core::game &game, script_voice::job_manager &state,
                       const std::shared_ptr<script_voice::voice_job> &job);

    /// Polls the voice pool before finished results are read, because the pool
    /// is what finalises a submitted worker.
    /// @param game Game services supplying state, settings and engine handles.
    static void poll_pool(core::game &game);

    /// Collects every finished job into its line and, once the last one is in,
    /// replaces the per-step status with the batch's outcome.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable batch state updated during the call.
    /// @param view View state read and updated for this frame.
    /// @param finished Finished jobs to fold into their lines.
    /// @param running True while other jobs of the batch still run.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void collect_finished(
        core::game &game, script_voice::job_manager &state, script_state &view,
        const std::deque<std::shared_ptr<script_voice::voice_job>> &finished,
        bool running);

    /// Starts a batch of `total` lines, resetting the counters and the status.
    /// @param state Mutable batch state the batch runs on.
    /// @param view View state showing the batch's progress.
    /// @param total Number of lines the batch will run.
    static void begin(script_voice::job_manager &state, script_state &view,
                      std::size_t total);

    /// Rebuilds the stage line only when its step, line or count changed, since
    /// the editor redraws every frame while the batch runs.
    /// @param state Mutable batch state updated during the call.
    /// @param view View state read and updated for this frame.
    /// @param value Stage the worker reached.
    /// @param line Zero-based index of the line being worked on.
    /// @param total Number of lines the batch runs.
    /// @throws std::bad_alloc when formatting the status line.
    static void set_stage_status(script_voice::job_manager &state,
                                 script_state &view, script_voice::phase value,
                                 std::size_t line, std::size_t total);

  private:
    static void finish(script_voice::job_manager &state,
                       const std::shared_ptr<script_voice::voice_job> &job);

    /// Stores a finished job's voice into its line; false when the editor moved
    /// to another script, the line is gone, or the job failed.
    /// @param script Script document being edited or exported.
    /// @param job Finished job whose voice is stored.
    /// @return True when the line received the voice.
    /// @throws std::bad_alloc when assigning the stored strings.
    static bool store_finished_line(data::script_document *script,
                                    const script_voice::voice_job &job);

    /// Adds one finished job's failure to the batch counters.
    /// @param state Mutable batch state whose counters advance.
    /// @param job Finished job whose failure is counted.
    static void count_failure(script_voice::job_manager &state,
                              const script_voice::voice_job &job);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_BATCH_H
