#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/headless.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/session.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/recording_manager.h"

namespace manotete::game::core {
namespace {
constexpr std::string_view settings_file_name = "settings.json";
} // namespace

state_handle open_headless_state() { return std::make_unique<state>(); }

bool load_settings_and_store(state &game) {
    engine::platform::paths paths;

    game.data = std::make_unique<data::store>(paths.user());
    game.settings_path = paths.user_join(settings_file_name);
    game.settings = core::defaults();
    core::load(game.settings, game.settings_path);

    engine::i18n::set_language(game.settings.language);
    game.settings.language = std::string(engine::i18n::language());

    bool renamed = false;

    for (const auto &[old_id, new_id] : game.data->load_renames().characters) {
        renamed = remap_lobby_character(game, old_id, new_id) || renamed;
    }

    return renamed;
}

void load_user_data(state &game) {
    if (load_settings_and_store(game)) {
        core::save(game.settings, game.settings_path);
    }
}
} // namespace manotete::game::core
