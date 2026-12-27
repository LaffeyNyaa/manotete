#include "manotete/game/ui/voice_job_runner.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/voice_completion_queue.h"

namespace manotete::game::ui {
namespace {
void post_completion(online_config_fields::voice_completion completion) {
    voice_completion_queue::instance().post(std::move(completion));
}

void run_voice_job(const voice_job_runner::voice_call &call) {
    online_config_fields::voice_completion completion;

    completion.screen = call.screen;
    completion.session = call.session;
    completion.delete_operation = call.delete_operation;

    try {
        engine::online::dashscope_client client;

        if (call.delete_operation && call.delete_all_operation) {
            std::vector<engine::online::dashscope_voice_entry> entries =
                client.voice_list(call.api_key, "");

            for (const engine::online::dashscope_voice_entry &entry : entries) {
                client.voice_delete(call.api_key, entry.voice_id);
            }
        } else if (call.delete_operation) {
            client.voice_delete(call.api_key, call.voice_id);
        } else {
            std::vector<engine::online::dashscope_voice_entry> entries =
                client.voice_list(call.api_key, "");

            completion.voice_ids.reserve(entries.size());

            std::ranges::transform(
                entries, std::back_inserter(completion.voice_ids),
                [](engine::online::dashscope_voice_entry &entry) {
                    return std::move(entry.voice_id);
                });
        }

        completion.ok = true;
    } catch (const std::exception &) {
        completion.ok = false;
    }

    post_completion(std::move(completion));
}
} // namespace

void voice_job_runner::submit(core::game &game,
                              online_config_fields::voices value,
                              voice_job_runner::voice_call call,
                              std::string_view failure_key) {
    auto job = std::make_unique<online_voice_job>();

    job->api_key = std::move(call.api_key);
    job->voice_id = std::move(call.voice_id);
    job->delete_operation = call.delete_operation;
    job->delete_all_operation = call.delete_all_operation;
    job->wanted = true;

    // The worker carries the call inside a shared_ptr, because copying the
    // strings of `call` into the task's std::function would be an allocation
    // that no catch can cover once the task is queued.
    const std::shared_ptr<voice_job_runner::voice_call> pending =
        std::make_shared<voice_job_runner::voice_call>();

    pending->screen = call.screen;
    pending->session = call.session;
    pending->api_key = job->api_key;
    pending->voice_id = job->voice_id;
    pending->delete_operation = call.delete_operation;
    pending->delete_all_operation = call.delete_all_operation;

    engine::core::task_pool *pool = game.online_tasks();

    // The job joins the busy list only after the task was queued, so an
    // allocation that fails above or a queue that refuses the task never
    // leaves a job in the list that no completion will ever pop.
    if (pool == nullptr || !pool->submit({
                               .work =
                                   [pending] {
                                       try {
                                           run_voice_job(*pending);
                                       } catch (const std::exception &) {
                                           // The completion never reaches the
                                           // screen, so the job is dropped
                                           // instead of applying a half-built
                                           // result; the catch body stays
                                           // trivial so nothing throws from it.
                                           pending->dropped = true;
                                       }
                                   },
                               .discard = [] {},
                           })) {
        game.lobby_ui().show_error(failure_key);
        return;
    }

    value.jobs->push_back(std::move(job));
}
} // namespace manotete::game::ui
