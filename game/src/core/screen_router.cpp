#include "manotete/game/core/screen_router.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/play/music.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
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
} // namespace

struct screen_router::impl {
    using draw_screen_fn = void (game::*)();

    game *owner;
    screen current_screen = screen::Menu;
    screen pending_screen = screen::Menu;
    float transition_alpha = 1.0F;
    bool transition_pending = false;
    float menu_cover = 0.0F;
    std::vector<std::string> transition_assets;
    bool transition_library_hold = false;
    bool assets_release_pending = false;

    /// One draw entry per screen in enumerator order, so `update` reaches every
    /// screen without its own branch.
    std::array<draw_screen_fn, 17> screen_drawers{
        &game::draw_menu,
        &game::draw_settings,
        &game::draw_about,
        &game::draw_character_list,
        &game::draw_character_edit,
        &game::draw_map_list,
        &game::draw_map_edit,
        &game::draw_scene_edit,
        &game::draw_script_list,
        &game::draw_script_edit,
        &game::draw_new,
        &game::draw_join,
        &game::draw_role_select,
        &game::draw_loading,
        &game::draw_play,
        &game::draw_recording_manager,
        &game::draw_play,
    };

    explicit impl(game &owner_ref) : owner(&owner_ref) {}

    void leave_session_screen(screen from, screen to) {
        if (screen_has_session(from) && !screen_has_session(to)) {
            owner->stop_music();
            owner->lobby_leave();

            // The menu backdrop keeps its textures in the shared cache while it
            // runs, so the cache is released only once it is stopped; the
            // game's loading and play screens are the ones that stop it.
            if (!owner->backdrop().started()) {
                assets_release_pending = true;
            }
        }
    }

    void release_transition_assets(screen from, screen to) const {
        if (is_map_editor_screen(from) && is_map_editor_screen(to)) {
            return;
        }

        owner->screens_ui().release_screen_assets(from);

        if (is_map_editor_screen(from)) {
            owner->screens_ui().release_screen_assets(
                from == screen::MapEdit ? screen::SceneEdit : screen::MapEdit);
        }
    }

    void commit_screen_switch() {
        const screen from = current_screen;
        const screen to = pending_screen;

        release_transition_assets(from, to);
        current_screen = to;
        transition_pending = false;
        owner->ui()->clear_widgets();
        owner->clear_departed_screen_dialogs();
        leave_session_screen(from, to);

        if (to == screen::Loading || to == screen::PlayState ||
            to == screen::Replay || to == screen::ScriptEdit) {
            owner->stop_menu_background();
        }

        if (to == screen::PlayState) {
            owner->begin_session_recording();
        } else if (from == screen::PlayState) {
            owner->end_session_recording();
        }

        if (to == screen::Menu) {
            owner->refresh_menu_background();
        }

        if (to == screen::RecordingManager) {
            owner->lobby_ui().enter_recording_manager();
        }

        transition_library_hold = to == screen::RecordingManager;
    }

    void fade_transition_in(float delta) {
        if (transition_alpha <= 0.0F) {
            return;
        }

        if (!transition_assets.empty()) {
            if (!owner->screens_ui().screen_paths_ready(transition_assets)) {
                return;
            }

            transition_assets.clear();
        }

        if (transition_library_hold) {
            const recording::library *library = owner->recordings().library();

            if (library != nullptr && library->busy()) {
                return;
            }

            transition_library_hold = false;
        }

        transition_alpha = engine::core::approach(
            transition_alpha, {.target = 0.0F, .speed = transition_speed},
            delta);
    }

    void dispatch() {
        const auto index = static_cast<std::size_t>(current_screen);

        if (index < screen_drawers.size()) {
            (owner->*screen_drawers.at(index))();
        }
    }

    void update_transition(float delta) {
        if (!transition_pending) {
            fade_transition_in(delta);
            return;
        }

        transition_alpha = engine::core::approach(
            transition_alpha, {.target = 1.0F, .speed = transition_speed},
            delta);

        if (transition_alpha >= 1.0F) {
            commit_screen_switch();
        }
    }

    void release_pending_assets() {
        if (!assets_release_pending) {
            return;
        }

        const bool covered = transition_alpha >= 1.0F;
        const bool settled = !transition_pending && transition_alpha <= 0.0F;

        if (!covered && !settled) {
            return;
        }

        assets_release_pending = false;

        assets::cache *cache = owner->assets();

        if (cache != nullptr) {
            cache->clear();
        }
    }
};

screen_router::screen_router(game &owner)
    : impl_(std::make_unique<impl>(owner)) {}

screen_router::~screen_router() = default;

void screen_router::set_screen(screen target) {
    if (target == impl_->current_screen) {
        return;
    }

    impl_->transition_assets.clear();
    impl_->pending_screen = target;
    impl_->transition_pending = true;
}

void screen_router::dispatch() { impl_->dispatch(); }

void screen_router::update_transition(float delta) {
    impl_->update_transition(delta);
}

void screen_router::release_pending_assets() {
    impl_->release_pending_assets();
}

void screen_router::set_assets_release_pending(bool value) {
    impl_->assets_release_pending = value;
}

void screen_router::set_transition_library_hold(bool value) {
    impl_->transition_library_hold = value;
}

void screen_router::set_cover(float value) { impl_->menu_cover = value; }

void screen_router::approach_cover(float target, float speed, float delta) {
    impl_->menu_cover = engine::core::approach(
        impl_->menu_cover, {.target = target, .speed = speed}, delta);
}

screen screen_router::current_screen() const { return impl_->current_screen; }

screen screen_router::pending_screen() const { return impl_->pending_screen; }

float screen_router::transition_alpha() const {
    return impl_->transition_alpha;
}

bool screen_router::transition_pending() const {
    return impl_->transition_pending;
}

bool screen_router::assets_release_pending() const {
    return impl_->assets_release_pending;
}

bool screen_router::transition_library_hold() const {
    return impl_->transition_library_hold;
}

float screen_router::menu_cover() const { return impl_->menu_cover; }

std::vector<std::string> &screen_router::transition_assets() {
    return impl_->transition_assets;
}

const std::vector<std::string> &screen_router::transition_assets() const {
    return impl_->transition_assets;
}

void screen_router::clear_transition_assets() {
    impl_->transition_assets.clear();
}
} // namespace manotete::game::core
