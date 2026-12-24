#include "manotete/game/ui/online_config_voices.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui::online_config_fields::voices_detail {
namespace {
struct voice_call;

struct online_config_voices_local {

    static void submit_voice_job(core::game &game,
                                 online_config_fields::voices value,
                                 voice_call call, std::string_view failure_key);
};
} // namespace
} // namespace manotete::game::ui::online_config_fields::voices_detail

namespace manotete::game::ui::online_config_fields::voices_detail {
namespace i18n = engine::i18n;

namespace {
/// Parameters of one voice operation; the worker owns its copy so no job object
/// has to outlive it.
struct voice_call {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    std::string_view screen;
    std::uint64_t session = 0;

    /// Set when the worker died before posting its completion, so the dropped
    /// job is at least recorded on the call that outlives it.
    bool dropped = false;
};

/// Handoffs between a finished voice worker and the screen that queued it; the
/// worker runs on a background task, so the queue needs its own lock.
struct voice_completion_queue {
    static voice_completion_queue &instance() {
        static voice_completion_queue instance;
        return instance;
    }

    void post(voice_completion completion) {
        const std::scoped_lock lock(mutex);
        completions.push_back(std::move(completion));
    }

    std::vector<voice_completion> take(std::string_view screen) {
        std::vector<voice_completion> taken;

        const std::scoped_lock lock(mutex);

        for (std::size_t index = 0; index < completions.size();) {
            if (completions.at(index).screen == screen) {
                taken.push_back(std::move(completions.at(index)));

                completions.erase(completions.begin() +
                                  static_cast<std::ptrdiff_t>(index));
            } else {
                ++index;
            }
        }

        return taken;
    }

    std::mutex mutex;
    std::vector<voice_completion> completions;
};

void post_completion(voice_completion completion) {
    voice_completion_queue::instance().post(std::move(completion));
}

void run_voice_job(const voice_call &call) {
    voice_completion completion;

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

void online_config_voices_local::submit_voice_job(
    core::game &game, voices value, voice_call call,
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
    const std::shared_ptr<voice_call> pending = std::make_shared<voice_call>();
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
} // namespace
} // namespace manotete::game::ui::online_config_fields::voices_detail

namespace manotete::game::ui {
void lobby_host::queue_list(online_config_fields::voices value) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields::voices_detail;

    online_config_voices_local::submit_voice_job(
        game, value,
        {
            .api_key = (*value.api_key),
            .voice_id = "",
            .delete_operation = false,
            .delete_all_operation = false,
            .screen = value.screen,
            .session = value.session,
        },
        i18n::key::roomClonedVoiceListFailed);
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void lobby_host::queue_delete(online_config_fields::voices value,
                              const std::string &voice_id) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields::voices_detail;

    online_config_voices_local::submit_voice_job(
        game, value,
        {
            .api_key = (*value.api_key),
            .voice_id = voice_id,
            .delete_operation = true,
            .delete_all_operation = false,
            .screen = value.screen,
            .session = value.session,
        },
        i18n::key::roomClonedVoiceDeleteFailed);
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void lobby_host::queue_delete_all(online_config_fields::voices value) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields::voices_detail;

    online_config_voices_local::submit_voice_job(
        game, value,
        {
            .api_key = (*value.api_key),
            .voice_id = "",
            .delete_operation = true,
            .delete_all_operation = true,
            .screen = value.screen,
            .session = value.session,
        },
        i18n::key::roomClonedVoiceDeleteFailed);
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void lobby_host::show_error(std::string_view key) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields::voices_detail;

    game.screens_ui().show_error(
        std::string(i18n::tr(i18n::key::errVoiceOperation)),
        std::string(i18n::tr(key)));
}
} // namespace manotete::game::ui

namespace manotete::game::ui::online_config_fields::voices_detail {
std::vector<voice_completion> take_completions(std::string_view screen) {
    return voice_completion_queue::instance().take(screen);
}
} // namespace manotete::game::ui::online_config_fields::voices_detail
