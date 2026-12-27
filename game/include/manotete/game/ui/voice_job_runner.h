#ifndef MANOTETE_GAME_UI_VOICE_JOB_RUNNER_H
#define MANOTETE_GAME_UI_VOICE_JOB_RUNNER_H

#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/game/ui/online_config_fields_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// Queues one cloned-voice operation on the game's online task pool and reports
/// its failure through the lobby's error dialog.
class voice_job_runner {
  public:
    /// Parameters of one voice operation; the worker owns its copy so no job
    /// object has to outlive it.
    struct voice_call {
        std::string api_key;
        std::string voice_id;
        bool delete_operation = false;
        bool delete_all_operation = false;
        std::string_view screen;
        std::uint64_t session = 0;

        /// Set when the worker died before posting its completion, so the
        /// dropped job is at least recorded on the call that outlives it.
        bool dropped = false;
    };

    /// Queues `call` for `value`'s screen and adds its job to the busy list.
    /// @param game Game whose online pool and error dialog are used.
    /// @param value Voice list the operation belongs to.
    /// @param call Operation to run on a worker thread.
    /// @param failure_key Localization key shown when the job cannot be queued.
    /// @throws std::bad_alloc when the job or its shared call is allocated.
    static void submit(core::game &game, online_config_fields::voices value,
                       voice_call call, std::string_view failure_key);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_VOICE_JOB_RUNNER_H
