#include "manotete/game/core/controller.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/file_dialogs.h"
#include "manotete/game/core/screen_flow.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/state.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
struct controller::impl : state {};

controller::controller(const config &source) : impl_(std::make_unique<impl>()) {
    core::state &game = *impl_;
    game.app = source.app;
    game.gpu = source.gpu;
    game.ui = source.ui;

    if (game.ui == nullptr) {
        throw std::runtime_error("game requires a UI context");
    }

    game.audio = source.audio;
    game.music = std::make_unique<play::music_director>();

    game.version =
        !source.version.empty() ? source.version : MANOTETE_PROJECT_VERSION;

    game.current_screen = screen::Menu;
    game.pending_screen = screen::Menu;
    game.transition_alpha = 1.0f;

    game.fps_window_start_ns = SDL_GetTicksNS();
    game.last_frame_ns = game.fps_window_start_ns;

    engine::platform::paths paths;
    game.settings_path = paths.user_join("settings.json");
    game.settings = core::defaults();
    core::load(game.settings, game.settings_path);
    engine::i18n::set_language(game.settings.language);
    game.settings.language = std::string(engine::i18n::language());

    SDL_strlcpy(game.nickname_buffer.data(), game.settings.nickname.c_str(),
                game.nickname_buffer.size());

    game.translation_available =
        engine::inference::bridge::translation_available();

    // The saved switch must describe what will actually run, so a room on a
    // machine without the local translation model never reverts to it.
    if (!game.translation_available && !game.settings.online_mt) {
        game.settings.online_mt = true;
        core::save(game.settings, game.settings_path);
    }

    apply_title(game);

    if (!game.settings.lobby_room_name.empty()) {
        SDL_strlcpy(game.lobby.room_name.data(),
                    game.settings.lobby_room_name.c_str(),
                    game.lobby.room_name.size());
    } else {
        const std::string room(engine::i18n::tr(engine::i18n::key::labelRoom));

        SDL_strlcpy(game.lobby.room_name.data(), room.c_str(),
                    game.lobby.room_name.size());
    }

    game.lobby.capacity = SDL_clamp(game.settings.lobby_capacity, 1,
                                    static_cast<int>(net::max_players));

    SDL_strlcpy(game.lobby.admin_password.data(),
                game.settings.lobby_admin_password.c_str(),
                game.lobby.admin_password.size());

    game.lobby.port =
        game.settings.lobby_port >= 1 && game.settings.lobby_port <= 65535
            ? game.settings.lobby_port
            : 13131;

    SDL_strlcpy(game.lobby.join_address.data(), "127.0.0.1:13131",
                game.lobby.join_address.size());

    game.data = std::make_unique<data::store>(paths.user());

    bool renamed = false;

    for (const auto &[old_id, new_id] : game.data->load_renames().characters) {
        renamed = remap_lobby_character(game, old_id, new_id) || renamed;
    }

    for (std::size_t index = 0; index < game.data->characters().size();
         ++index) {
        if (game.data->characters()[index].id ==
            game.settings.lobby_character_id) {
            game.lobby.character_index = index;
            break;
        }
    }

    game.lobby.host_roles = game.settings.lobby_host_roles;
    game.lobby.bots = game.settings.bots;

    for (const core::lobby_role &saved : game.settings.lobby_roles) {
        for (const data::character &character_data : game.data->characters()) {
            if (character_data.id != saved.character_id) {
                continue;
            }

            core::host_role role;
            role.character_id = saved.character_id;
            role.unique = saved.unique;
            game.lobby.prepared_roles.push_back(std::move(role));
            break;
        }
    }

    if (renamed) {
        save_settings(game);
    }

    game.assets = std::make_unique<assets::cache>(*source.gpu);
    game.dialog_mutex = SDL_CreateMutex();
    game.tasks = std::make_unique<engine::core::task_pool>(1);
    game.online_tasks = std::make_unique<engine::core::task_pool>(1);

    const std::string recordings_root =
        recording::recordings_root(game.data->user_dir());

    game.recordings =
        std::make_unique<recording::library>(recordings_root, *game.tasks);

    /** The worker outlives this frame, so its path travels in a shared pointer:
        copying a captured string would allocate inside the pool's noexcept task
        wrapper. */
    const auto recover_root = std::make_shared<std::string>(recordings_root);

    game.tasks->submit(
        [recover_root]() { recording::recover_recordings(*recover_root); });

    game.audio->set_music_volume(game.settings.music_volume);
    game.audio->set_voice_volume(game.settings.voice_volume);

    core::refresh_menu_background(game);

#ifdef __ANDROID__
    // Android always runs fullscreen; the display mode option is disabled.
    game.settings.display_mode = 0;
#endif

    game.fullscreen = game.settings.display_mode == 0;
    SDL_SetWindowFullscreen(game.app->window(), game.fullscreen);
}

controller::~controller() = default;

void controller::handle_event(const SDL_Event &event) {
    impl_->ui->handle_event(event);

    if (impl_->script_view == nullptr) {
        return;
    }

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        // A video export capture renders through this same UI context inside
        // the update, and its begin_frame consumes the events queued above
        // before the app frame can react to them, so the capture waits.
        impl_->script_view->video_export.input_seen = true;
        break;
    default:
        break;
    }
}

void controller::update(int width, int height, int pixel_width,
                        int pixel_height) {
    core::state &game = *impl_;
    process_dialog_result(game);
    editor::poll_import(game);
    core::poll_package_import(game);
    core::poll_package_export(game);
    core::poll_script_package(game);
    game.assets->pump();
    ui::pump_file_failures(game);

    if (game.script_view != nullptr &&
        game.script_view->video_export.input_seen) {
        game.script_view->video_export.input_seen = false;
    } else {
        ui::script_export::update(game);
    }

    if (game.session != nullptr) {
        game.session->update();
        game.session->flush();

        if (game.current_screen == screen::PlayState) {
            const net::session_player *self = game.session->self();

            if (self != nullptr && self->info.scene >= 0 &&
                static_cast<std::size_t>(self->info.scene) <
                    game.session->map.scenes.size() &&
                game.audio != nullptr) {
                const net::session_scene &scene =
                    game.session->map
                        .scenes[static_cast<std::size_t>(self->info.scene)];

                const std::uint64_t context = play::pack_voice_context(
                    {.scene = self->info.scene,
                     .indoor_echo = scene.indoor_echo});

                game.audio->set_listener({.position = scene.position,
                                          .yaw = scene.yaw,
                                          .context = context});
            }

            if (game.audio != nullptr && game.music != nullptr) {
                /** A script playback drives the music itself, so the scene's
                   own track must not replace the one the script asked for. */
                const int scene_index =
                    self != nullptr && !game.session->script.active
                        ? self->info.scene
                        : -1;

                game.music->update(game.session->map, scene_index, *game.audio,
                                   game.session->global_music_index, false);
            }
        }

        const bool session_screen = game.current_screen == screen::RoleSelect ||
                                    game.current_screen == screen::Loading ||
                                    game.current_screen == screen::PlayState;

        if (session_screen &&
            game.session->current_stage == net::stage::Closed &&
            !game.transition_pending) {
            const char *failure = game.session->error_text();

            const std::string title = std::string(
                engine::i18n::tr(engine::i18n::key::netDisconnected));

            std::string message = failure != nullptr ? failure : "";

            if (message.empty()) {
                message = std::string(
                    engine::i18n::tr(engine::i18n::key::netConnectionFailed));
            }

            if (game.current_screen == screen::PlayState) {
                stop_music(game);
            }

            set_screen(game, screen::Menu);
            ui::show_error(game, title, message);
        }
    }

    net::poll_server_browser(game);

    const std::uint64_t frame_ns = SDL_GetTicksNS();

    const float delta =
        static_cast<float>(frame_ns - game.last_frame_ns) / 1.0e9f;

    game.last_frame_ns = frame_ns;

    game.ui->begin_frame({.width = width, .height = height},
                         {.width = pixel_width, .height = pixel_height}, delta);

    core::update_recording_flow(game);
    update_transition(game);
    release_pending_assets(game);

    engine::ui::frame_state &frame = game.ui->frame();

    frame.blocked = game.transition_pending || game.transition_alpha > 0.0f ||
                    game.menu_cover > 0.0f || ui::overlay_blocking(game);

    if (game.language_changed) {
        game.language_changed = false;
        game.ui->reset_text_cache();
    }

    switch (game.current_screen) {
    case screen::Menu:
        ui::draw_menu(game);
        break;
    case screen::Settings:
        ui::draw_settings(game);
        break;
    case screen::About:
        ui::draw_about(game);
        break;
    case screen::CharacterList:
        ui::draw_character_list(game);
        break;
    case screen::CharacterEdit:
        ui::draw_character_edit(game);
        break;
    case screen::MapList:
        ui::draw_map_list(game);
        break;
    case screen::MapEdit:
        ui::draw_map_edit(game);
        break;
    case screen::SceneEdit:
        ui::draw_scene_edit(game);
        break;
    case screen::ScriptList:
        ui::draw_script_list(game);
        break;
    case screen::ScriptEdit:
        ui::draw_script_edit(game);
        break;
    case screen::NewGame:
        ui::draw_new(game);
        break;
    case screen::JoinGame:
        ui::draw_join(game);
        break;
    case screen::RoleSelect:
        ui::draw_role_select(game);
        break;
    case screen::Loading:
        ui::draw_loading(game);
        break;
    case screen::PlayState:
        ui::draw_play(game);
        break;
    case screen::RecordingManager:
        ui::draw_recording_manager(game);
        break;
    case screen::Replay:
        ui::draw_play(game);
        break;
    }

    ui::draw_overlays(game);
    game.ui->set_cover(std::max(game.transition_alpha, game.menu_cover));
    game.ui->end_frame();
}

void controller::draw(const engine::platform::frame &frame) {
    core::state &game = *impl_;

    impl_->gpu->begin_frame(frame.pixel_width, frame.pixel_height);
    impl_->ui->render();
    impl_->gpu->present();

    const std::uint64_t now = SDL_GetTicksNS();

    ++game.fps_frame_count;

    const std::uint64_t elapsed = now - game.fps_window_start_ns;

    if (elapsed >= 1'000'000'000) {
        float measured = static_cast<float>(game.fps_frame_count) * 1.0e9f /
                         static_cast<float>(elapsed);

        // A vsynced swap chain can queue presents faster than it shows them, so
        // the presented count never proves a rate above the panel's refresh.
        const SDL_DisplayID display =
            SDL_GetDisplayForWindow(game.app->window());

        const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(display);

        if (mode != nullptr && mode->refresh_rate > 1.0f) {
            measured = std::min(measured, mode->refresh_rate);
        }

        game.fps = measured;
        game.fps_frame_count = 0;
        game.fps_window_start_ns = now;
    }
}
} // namespace manotete::game::core
