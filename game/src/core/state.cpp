#include "mano/game/core/state.h"

#include "mano/game/assets/cache.h"
#include "mano/game/editor/editor.h"
#include "mano/game/net/session.h"
#include "mano/game/play/music.h"
#include "mano/game/play/net_driver.h"
#include "mano/game/recording/library.h"
#include "mano/game/recording/playback.h"
#include "mano/game/recording/recorder.h"
#include "mano/game/ui/menu_background.h"
#include "mano/game/ui/recording_manager.h"
#include "mano/game/ui/script_voice.h"

namespace mano::game::core {

state::state() = default;

state::~state() {
    // The voice workers reach into the job manager and the inference bridge it
    // holds, so they must finish before the pools below are joined.
    ui::script_voice::cancel(*this);

    if (recorder != nullptr) {
        recorder->finish();
        recorder.reset();
    }

    playback.reset();
    menu_background_next.reset();
    menu_background.reset();
    recordings.reset();

    // The pools join their workers before the job objects die: a worker still
    // running reaches into its job directly, and the pools are declared above
    // those jobs, so letting them die with the rest of the members would free
    // the jobs first and leave the worker writing into freed memory.
    tasks.reset();

    online_tasks.reset();
    import_job.reset();
    package_job.reset();
    package_export.reset();
    script_package.reset();
    music.reset();

    if (gpu != nullptr && github_icon != engine::gpu::texture_none) {
        gpu->texture_destroy(github_icon);
    }

    if (dialog_mutex != nullptr) {
        SDL_DestroyMutex(dialog_mutex);
    }
}

std::string absolute_path(state &game, const std::string &relative) {
    return game.data->path(relative);
}

} // namespace mano::game::core
