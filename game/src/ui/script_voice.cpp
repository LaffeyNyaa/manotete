#include "manotete/game/ui/script_voice.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_voice_batch.h"
#include "manotete/game/ui/script_voice_eligibility.h"
#include "manotete/game/ui/script_voice_job.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
void ui::script_work_host::generate(
    const script_voice::script_line_target &target) const {
    core::game &game = owner();

    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

    script_voice::job_manager &state = detail::script_voice_batch::state(game);
    const std::size_t index = script_voice::current_script(game);

    if (game.script_view() == nullptr || game.script_view()->voice_busy ||
        index >= game.data()->scripts().size()) {
        return;
    }

    const data::script_document &script = game.data()->scripts().at(index);

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes.at(scene_index).lines.size()) {
        return;
    }

    detail::script_voice_batch::begin(state, *game.script_view(), 1);

    detail::script_voice_batch::submit(
        game, state,
        detail::script_voice_batch::make_job(game, script, scene_index,
                                             line_index, state.cancelled));
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::script_work_host::generate_all() const {
    core::game &game = owner();

    script_voice::job_manager &state = detail::script_voice_batch::state(game);
    const std::size_t index = script_voice::current_script(game);

    if (game.script_view() == nullptr || game.script_view()->voice_busy ||
        index >= game.data()->scripts().size()) {
        return;
    }

    const data::script_document &script = game.data()->scripts().at(index);
    std::vector<std::pair<std::size_t, std::size_t>> pending;

    for (std::size_t scene_index = 0; scene_index < script.scenes.size();
         ++scene_index) {
        const std::vector<data::script_line> &lines =
            script.scenes.at(scene_index).lines;

        for (std::size_t line_index = 0; line_index < lines.size();
             ++line_index) {
            if (script_voice::line_can_generate(game, lines.at(line_index))) {
                pending.emplace_back(scene_index, line_index);
            }
        }
    }

    if (pending.empty()) {
        return;
    }

    detail::script_voice_batch::begin(state, *game.script_view(),
                                      pending.size());

    for (const auto &[scene_index, line_index] : pending) {
        detail::script_voice_batch::submit(
            game, state,
            detail::script_voice_batch::make_job(game, script, scene_index,
                                                 line_index, state.cancelled));
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::script_work_host::remove(
    const script_voice::script_line_target &target) const {
    core::game &game = owner();

    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

    const std::size_t index = script_voice::current_script(game);

    if (index >= game.data()->scripts().size()) {
        return;
    }

    data::script_document &script = game.data()->scripts().at(index);

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes.at(scene_index).lines.size()) {
        return;
    }

    data::script_line &line =
        script.scenes.at(scene_index).lines.at(line_index);

    const std::string voice = line.voice;

    line.voice.clear();
    line.voice_ready = false;
    line.spoken_text.clear();
    std::ignore = game.data()->script_save(script);

    if (!voice.empty()) {
        // Quiet: a second window auditioning this very voice has the file open
        // on purpose, and the script already dropped its reference.
        engine::platform::file::file_io::remove_quiet(game.data()->path(voice));
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::script_work_host::script_voice_update() const {
    core::game &game = owner();

    script_voice::job_manager *state_ptr =
        detail::script_voice_batch::find(game);

    if (state_ptr == nullptr) {
        return;
    }

    script_voice::job_manager &state = *state_ptr;
    std::deque<std::shared_ptr<script_voice::voice_job>> finished;
    bool running = false;

    {
        const std::scoped_lock lock(state.mutex);
        finished.swap(state.done);
        running = !state.running.empty();
    }

    detail::script_voice_batch::poll_pool(game);

    if (game.script_view() == nullptr) {
        return;
    }

    ui::script_state &view = *game.script_view();

    if (!finished.empty()) {
        detail::script_voice_batch::collect_finished(game, state, view,
                                                     finished, running);
    }

    view.voice_busy = running;

    if (running) {
        detail::script_voice_batch::set_stage_status(
            state, view,
            static_cast<script_voice::phase>(
                state.phase.load(std::memory_order_relaxed)),
            std::min(view.voice_done + 1, view.voice_total), view.voice_total);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::script_work_host::cancel() const {
    core::game &game = owner();

    script_voice::job_manager *state_ptr =
        detail::script_voice_batch::find(game);

    if (state_ptr == nullptr) {
        return;
    }

    script_voice::job_manager &state = *state_ptr;

    {
        std::unique_lock<std::mutex> lock(state.mutex);

        if (state.cancelled != nullptr) {
            state.cancelled->store(true);

            state.finished.wait(lock,
                                [&state] { return state.running.empty(); });

            state.done.clear();
            state.cancelled.reset();
            state.status_phase = std::nullopt;
        }
    }

    // The pool must finish what it still holds before the sessions drop, so a
    // worker never reaches a client or a model the editor already released.
    engine::core::task_pool *pool = detail::script_voice_batch::pool(game);

    while (pool != nullptr && pool->poll()) {
    }

    {
        const std::scoped_lock lock(state.backend_mutex);
        state.local_bridge.reset();
    }

    if (game.script_view() != nullptr) {
        ui::script_state &view = *game.script_view();
        view.voice_busy = false;
        view.voice_total = 0;
        view.voice_done = 0;
        view.voice_status.clear();
    }
}
} // namespace manotete::game::ui
