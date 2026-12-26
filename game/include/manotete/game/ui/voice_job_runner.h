#ifndef MANOTETE_GAME_UI_VOICE_JOB_RUNNER_H
#define MANOTETE_GAME_UI_VOICE_JOB_RUNNER_H

#include <string_view>

#include "manotete/game/ui/online_config_fields_types.h"
#include "manotete/game/ui/online_config_voices_internal_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// Queues one cloned-voice operation on the game's online task pool and reports
/// its failure through the lobby's error dialog.
class voice_job_runner {
  public:
    /// Queues `call` for `value`'s screen and adds its job to the busy list.
    /// @param game Game whose online pool and error dialog are used.
    /// @param value Voice list the operation belongs to.
    /// @param call Operation to run on a worker thread.
    /// @param failure_key Localization key shown when the job cannot be queued.
    /// @throws std::bad_alloc when the job or its shared call is allocated.
    static void submit(core::game &game, online_config_fields::voices value,
                       voice_call call, std::string_view failure_key);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_VOICE_JOB_RUNNER_H
