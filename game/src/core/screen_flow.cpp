#include "screen_flow.h"

#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/anim.h"
#include "mano/engine/i18n/locale.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/net/lobby.h"
#include "mano/game/play/music.h"
#include "mano/game/recording/library.h"
#include "mano/game/recording/playback.h"
#include "mano/game/ui/recording_manager.h"
#include "mano/game/ui/screen_assets.h"
#include "mano/game/ui/state.h"

namespace mano::game::core {

namespace {

constexpr float transition_speed = 4.0f;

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

} // namespace

void stop_music(core::state &game) {
    if (game.music != nullptr && game.audio != nullptr) {
        game.music->stop(*game.audio);
    }
}

void update_transition(core::state &game) {
    const float delta = game.ui->frame().dt;

    if (game.transition_pending) {
        game.transition_alpha = engine::core::approach(
            game.transition_alpha, 1.0f, delta, transition_speed);

        if (game.transition_alpha >= 1.0f) {
            const screen from = game.current_screen;
            const screen to = game.pending_screen;

            release_transition_assets(game, from, to);
            game.current_screen = to;
            game.transition_pending = false;
            game.ui->clear_widgets();
            ui::clear_departed_screen_dialogs(game);
            leave_session_screen(game, from, to);

            if (to == screen::Menu) {
                std::vector<std::string> protected_dirs;

                if (!game.menu_background_directory.empty()) {
                    protected_dirs.push_back(game.menu_background_directory);
                }

                if (game.playback != nullptr) {
                    protected_dirs.push_back(game.playback->directory());
                }

                if (game.recordings != nullptr) {
                    game.recordings->prune_short(std::move(protected_dirs));
                }

                core::refresh_menu_background(game);
            }

            if (to == screen::Loading || to == screen::PlayState ||
                to == screen::Replay || to == screen::ScriptEdit) {
                core::stop_menu_background(game);
            }

            if (to == screen::PlayState) {
                core::begin_session_recording(game);
            } else if (from == screen::PlayState) {
                core::end_session_recording(game);
            }

            if (to == screen::RecordingManager) {
                ui::enter_recording_manager(game);
            }

            game.transition_library_hold = to == screen::RecordingManager;
        }

        return;
    }

    if (game.transition_alpha > 0.0f) {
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
            game.transition_alpha, 0.0f, delta, transition_speed);
    }
}

void release_pending_assets(core::state &game) {
    if (!game.assets_release_pending) {
        return;
    }

    const bool covered = game.transition_alpha >= 1.0f;

    const bool settled =
        !game.transition_pending && game.transition_alpha <= 0.0f;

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
    const auto title = engine::i18n::tr(engine::i18n::key::gameTitle);
    SDL_SetWindowTitle(game.app->window(), title.data());
}

void apply_display_mode(core::state &game, int display_mode) {
    const bool fullscreen = display_mode == 0;

    if (fullscreen == game.fullscreen) {
        return;
    }

    game.fullscreen = fullscreen;
    SDL_SetWindowFullscreen(game.app->window(), fullscreen);
}

} // namespace mano::game::core
