#include "manotete/game/core/screen_flow.h"

#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/play/music.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
namespace {
constexpr float transition_speed = 4.0F;

bool screen_has_session(screen target) {
    return target == screen::JoinGame || target == screen::RoleSelect ||
           target == screen::Loading || target == screen::PlayState;
}

bool is_map_editor_screen(screen target) {
    return target == screen::MapEdit || target == screen::SceneEdit;
}

void leave_session_screen(core::state &game, screen from, screen to) {
    if (screen_has_session(from) && !screen_has_session(to)) {
        stop_music(game);
        net::lobby_leave(game);

        // The menu backdrop keeps its textures in the shared cache while it
        // runs, so the cache is released only once it is stopped; the game's
        // loading and play screens are the ones that stop it.
        if (!game.menu_background_started) {
            game.assets_release_pending = true;
        }
    }
}

void release_transition_assets(core::state &game, screen from, screen to) {
    if (is_map_editor_screen(from) && is_map_editor_screen(to)) {
        return;
    }

    ui::release_screen_assets(game, from);

    if (is_map_editor_screen(from)) {
        ui::release_screen_assets(game, from == screen::MapEdit
                                            ? screen::SceneEdit
                                            : screen::MapEdit);
    }
}

/// Swaps the pending screen in at full black and runs every side effect the
/// two screens have on each other.
void commit_screen_switch(core::state &game) {
    const screen from = game.current_screen;
    const screen to = game.pending_screen;

    release_transition_assets(game, from, to);
    game.current_screen = to;
    game.transition_pending = false;
    game.ui->clear_widgets();
    ui::clear_departed_screen_dialogs(game);
    leave_session_screen(game, from, to);

    if (to == screen::Loading || to == screen::PlayState ||
        to == screen::Replay || to == screen::ScriptEdit) {
        core::stop_menu_background(game);
    }

    if (to == screen::PlayState) {
        core::begin_session_recording(game);
    } else if (from == screen::PlayState) {
        core::end_session_recording(game);
    }

    if (to == screen::Menu) {
        core::refresh_menu_background(game);
    }

    if (to == screen::RecordingManager) {
        ui::enter_recording_manager(game);
    }

    game.transition_library_hold = to == screen::RecordingManager;
}

/// Runs the fade-in half: holds the fade out until the incoming screen's
/// assets are resident and the recording library has settled.
void fade_transition_in(core::state &game, float delta) {
    if (game.transition_alpha <= 0.0F) {
        return;
    }

    if (!game.transition_assets.empty()) {
        if (!ui::screen_paths_ready(game, game.transition_assets)) {
            return;
        }

        game.transition_assets.clear();
    }

    if (game.transition_library_hold) {
        if (game.recordings != nullptr && game.recordings->busy()) {
            return;
        }

        game.transition_library_hold = false;
    }

    game.transition_alpha = engine::core::approach(
        game.transition_alpha, {.target = 0.0F, .speed = transition_speed},
        delta);
}
} // namespace

void stop_music(core::state &game) {
    if (game.music != nullptr && game.audio != nullptr) {
        game.music->stop(*game.audio);
    }
}

void update_transition(core::state &game) {
    const float delta = game.ui->frame().dt;

    if (!game.transition_pending) {
        fade_transition_in(game, delta);
        return;
    }

    game.transition_alpha = engine::core::approach(
        game.transition_alpha, {.target = 1.0F, .speed = transition_speed},
        delta);

    if (game.transition_alpha >= 1.0F) {
        commit_screen_switch(game);
    }
}

void release_pending_assets(core::state &game) {
    if (!game.assets_release_pending) {
        return;
    }

    const bool covered = game.transition_alpha >= 1.0F;

    const bool settled =
        !game.transition_pending && game.transition_alpha <= 0.0F;

    if (!covered && !settled) {
        return;
    }

    game.assets_release_pending = false;

    if (game.assets != nullptr) {
        game.assets->clear();
    }
}

void set_screen(core::state &game, screen target) {
    if (target == game.current_screen) {
        return;
    }

    game.transition_assets.clear();
    game.pending_screen = target;
    game.transition_pending = true;
}

void apply_title(core::state &game) {
    const std::string title(engine::i18n::tr(engine::i18n::key::gameTitle));
    SDL_SetWindowTitle(game.app->window(), title.c_str());
}

void apply_display_mode(core::state &game, int display_mode) {
    const bool fullscreen = display_mode == 0;

    if (fullscreen == game.fullscreen) {
        return;
    }

    game.fullscreen = fullscreen;
    SDL_SetWindowFullscreen(game.app->window(), fullscreen);
}
} // namespace manotete::game::core
