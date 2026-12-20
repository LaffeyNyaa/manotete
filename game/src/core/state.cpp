#include "manotete/game/core/state.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::core {
state::state() : preset_voice_preview(std::make_unique<ui::voice_preview>()) {}

state::~state() {
    // The voice workers reach into the job manager and the inference bridge it
    // holds, so they must finish before the pools below are joined.
    ui::script_voice::cancel(*this);

    // The preview sounds through the audio device the app owns, which outlives
    // this state; stopping it now leaves no owner behind for the next screen.
    preset_voice_preview.reset();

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

void assign_lobby_roles(const std::vector<lobby_role> &saved,
                        const std::vector<data::character> &characters,
                        std::vector<host_role> &roles) {
    for (const lobby_role &entry : saved) {
        const auto found = std::ranges::find(characters, entry.character_id,
                                             &data::character::id);

        if (found == characters.end()) {
            continue;
        }

        host_role role;
        role.character_id = entry.character_id;
        role.unique = entry.unique;
        roles.push_back(std::move(role));
    }
}

std::optional<std::size_t>
remembered_floor_index(const std::vector<float> &floors,
                       std::optional<float> remembered) {
    if (floors.empty()) {
        return {};
    }

    if (remembered.has_value()) {
        const int level = static_cast<int>(
            std::lround(remembered.value() / data::floor_height));

        for (std::size_t index = 0; index < floors.size(); ++index) {
            const int stored = static_cast<int>(
                std::lround(floors.at(index) / data::floor_height));

            if (stored == level) {
                return index;
            }
        }
    }

    return std::size_t{0};
}
} // namespace manotete::game::core
