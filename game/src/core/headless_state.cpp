#include "mano/game/core/headless.h"

#include <string>

#include "mano/engine/core/settings.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/paths.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/editor/editor.h"
#include "mano/game/net/session.h"
#include "mano/game/recording/library.h"
#include "mano/game/recording/playback.h"
#include "mano/game/recording/recorder.h"
#include "mano/game/ui/menu_background.h"
#include "mano/game/ui/recording_manager.h"

namespace mano::game::core {
namespace {

constexpr const char *settings_file_name = "settings.json";

} // namespace

void close_headless_state(state *game) { delete game; }

state_handle open_headless_state() {
    return state_handle(new state(), close_headless_state);
}

void load_user_data(state &game) {
    engine::platform::paths paths;

    game.data = std::make_unique<data::store>(paths.user());
    game.settings_path = paths.user_join(settings_file_name);
    game.settings = engine::core::defaults();
    engine::core::load(game.settings, game.settings_path);

    engine::i18n::set_language(game.settings.language);
    game.settings.language = std::string(engine::i18n::language());

    bool renamed = false;

    for (const auto &[old_id, new_id] : game.data->load_renames().characters) {
        renamed = remap_lobby_character(game, old_id, new_id) || renamed;
    }

    if (renamed) {
        engine::core::save(game.settings, game.settings_path);
    }
}

} // namespace mano::game::core
