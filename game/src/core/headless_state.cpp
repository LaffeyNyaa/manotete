#include <string>

#include "manotete/engine/core/settings.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/headless.h"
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

} // namespace manotete::game::core
