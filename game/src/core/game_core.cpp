#include "manotete/game/core/game_core.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::core {
game_core::game_core(game &owner_ref)
    : owner(owner_ref),
      preset_voice_preview(std::make_unique<ui::voice_preview>()) {}

void game_core::shutdown() {
    // The voice workers reach into the job manager and the inference bridge
    // it holds, so they must finish before the pools below are joined.
    owner.script_work_ui().cancel();

    // The preview sounds through the audio device the app owns, which
    // outlives this game; stopping it now leaves no owner behind.
    preset_voice_preview.reset();
    backdrop.shutdown();
    recordings.shutdown();
    packages.shutdown();

    // The pools join their workers before the job objects die: a worker
    // still running reaches into its job directly, and the pools are
    // declared after the jobs, so they are destroyed first here.
    tasks.reset();
    online_tasks.reset();
    import_job.reset();
    music.reset();
    music_arbitrator.reset();

    if (gpu != nullptr && github_icon != engine::gpu::texture_none) {
        gpu->texture_destroy(github_icon);
    }

    SDL_Mutex *mutex = dialogs.mutex();

    if (mutex != nullptr) {
        SDL_DestroyMutex(mutex);
    }
}

void game_core::configure_runtime(const game::config &source) {
    app = source.app;
    gpu = source.gpu;
    ui = source.ui;

    if (ui == nullptr) {
        throw std::runtime_error("game requires a UI context");
    }

    audio = source.audio;
    music_arbitrator = std::make_unique<play::music_arbitrator>();
    music = std::make_unique<play::music_director>(*music_arbitrator);

    version =
        !source.version.empty() ? source.version : MANOTETE_PROJECT_VERSION;

    screens.set_screen(screen::Menu);
    fps_window_start_ns = SDL_GetTicksNS();
    last_frame_ns = fps_window_start_ns;
}

void game_core::setup_saved_state() {
    const bool renamed = owner.load_settings_and_store();

    SDL_strlcpy(nickname_buffer.data(), settings.nickname.c_str(),
                nickname_buffer.size());

    translation_available = engine::inference::bridge::translation_available();

    if (!translation_available && !settings.online_mt) {
        settings.online_mt = true;
        settings_io::save(settings, settings_path);
    }

    owner.apply_title();

    lobby.fill_from_settings(settings,
                             engine::i18n::tr(engine::i18n::key::labelRoom));

    for (std::size_t index = 0; index < data->characters().size(); ++index) {
        if (data->characters().at(index).id == settings.lobby_character_id) {
            lobby.state().character_index = index;
            break;
        }
    }

    lobby.state().host_roles = settings.lobby_host_roles;
    lobby.state().bots = settings.bots;

    lobby_form::assign_lobby_roles(settings.lobby_roles, data->characters(),
                                   lobby.state().prepared_roles);

    if (renamed) {
        owner.save_settings();
    }
}

void game_core::start_services(const game::config &source) {
    assets = std::make_unique<assets::cache>(*source.gpu);
    tasks = std::make_unique<engine::core::task_pool>(1);
    online_tasks = std::make_unique<engine::core::task_pool>(1);

    const std::string recordings_root =
        recording::recordings_root(data->user_dir());

    recordings.set_library(
        std::make_unique<recording::library>(recordings_root, *tasks));

    // The worker outlives this frame, so its path travels in a shared
    // pointer: copying a captured string would allocate inside the pool's
    // noexcept task wrapper.
    const auto recover_root = std::make_shared<std::string>(recordings_root);

    tasks->submit({
        .work =
            [recover_root] {
                recording::recorder_ops::recover_recordings(*recover_root);
            },
        .discard = {},
    });

    audio->set_music_volume(settings.music_volume);
    audio->set_voice_volume(settings.voice_volume);

    owner.refresh_menu_background();
}

void game_core::apply_window_mode() {
#ifdef __ANDROID__
    // Android always runs fullscreen; the display mode option is disabled.
    settings.display_mode = 0;
#endif

    fullscreen = settings.display_mode == 0;
    SDL_SetWindowFullscreen(app->window(), fullscreen);
}

void game_core::update_play_audio(net::session &session_ref) const {
    const net::session_player *self = session_ref.room().self();

    if (self != nullptr && self->info.scene >= 0 &&
        static_cast<std::size_t>(self->info.scene) <
            session_ref.room().map.scenes.size() &&
        audio != nullptr) {
        const net::session_scene &scene = session_ref.room().map.scenes.at(
            static_cast<std::size_t>(self->info.scene));

        const std::uint64_t context = play::pack_voice_context({
            .scene = self->info.scene,
            .indoor_echo = scene.indoor_echo,
        });

        audio->set_listener({
            .position = scene.position,
            .yaw = scene.yaw,
            .context = context,
        });
    }

    if (audio == nullptr || music == nullptr) {
        return;
    }

    // A script playback drives the music itself, so the scene's
    // own track must not replace the one the script asked for. The wire
    // snapshot carries -1 for a player that stands in no scene.
    const std::optional<int> scene_index =
        (self != nullptr && !session_ref.room().script.active &&
         self->info.scene >= 0)
            ? std::optional<int>{self->info.scene}
            : std::nullopt;

    music->update(session_ref.room().map, scene_index, *audio,
                  session_ref.room().global_music_index, false);
}

void game_core::report_session_closed(const net::session &session_ref) {
    const screen current = screens.current_screen();

    const bool session_screen = current == screen::RoleSelect ||
                                current == screen::Loading ||
                                current == screen::PlayState;

    if (!session_screen ||
        session_ref.context().current_stage != net::stage::Closed ||
        screens.transition_pending()) {
        return;
    }

    const std::string_view failure = session_ref.error_text();

    const std::string title =
        std::string(engine::i18n::tr(engine::i18n::key::netDisconnected));

    std::string message{failure};

    if (message.empty()) {
        message = std::string(
            engine::i18n::tr(engine::i18n::key::netConnectionFailed));
    }

    if (current == screen::PlayState) {
        owner.stop_music();
    }

    owner.set_screen(screen::Menu);
    owner.show_error(title, message);
}

void game_core::update_session() {
    if (session == nullptr) {
        return;
    }

    session->update();
    session->flush();

    if (screens.current_screen() == screen::PlayState) {
        update_play_audio(*session);
    }

    report_session_closed(*session);
}

void game_core::handle_event(const SDL_Event &event) const {
    ui->handle_event(event);

    if (script_view == nullptr) {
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
        // A video export capture renders through this same UI context
        // inside the update, and its begin_frame consumes the events
        // queued above before the app frame can react to them, so the
        // capture waits.
        script_view->video_export.input_seen = true;
        break;
    default:
        break;
    }
}

void game_core::update(const engine::platform::frame &window) {
    dialogs.process_dialog_result();
    owner.poll_import();
    packages.poll_import();
    packages.poll_export();
    packages.poll_script_package();
    assets->pump();
    dialogs.pump_file_failures();

    if (script_view != nullptr && script_view->video_export.input_seen) {
        script_view->video_export.input_seen = false;
    } else {
        owner.script_work_ui().script_export_update();
    }

    update_session();
    owner.poll_server_browser();

    const std::uint64_t frame_ns = SDL_GetTicksNS();

    const float delta = static_cast<float>(frame_ns - last_frame_ns) / 1.0e9F;

    last_frame_ns = frame_ns;

    ui->begin_frame(
        {.width = window.width, .height = window.height},
        {.width = window.pixel_width, .height = window.pixel_height}, delta);

    owner.update_recording_flow();
    screens.update_transition(delta);
    screens.release_pending_assets();

    engine::ui::frame &frame = ui->frame();

    frame.focus().set_blocked(
        screens.transition_pending() || screens.transition_alpha() > 0.0F ||
        screens.menu_cover() > 0.0F || ui::overlay_blocking(owner));

    if (language_changed) {
        language_changed = false;
        ui->reset_text_cache();
    }

    screens.dispatch();
    owner.screens_ui().draw_overlays();

    ui->set_cover(std::max(screens.transition_alpha(), screens.menu_cover()));

    ui->end_frame();
}

void game_core::draw(const engine::platform::frame &frame) {
    gpu->begin_frame(
        {.width = frame.pixel_width, .height = frame.pixel_height});

    ui->render();
    gpu->present();

    const std::uint64_t now = SDL_GetTicksNS();

    ++fps_frame_count;

    const std::uint64_t elapsed = now - fps_window_start_ns;

    if (elapsed >= 1'000'000'000) {
        float measured = static_cast<float>(fps_frame_count) * 1.0e9F /
                         static_cast<float>(elapsed);

        // A vsynced swap chain can queue presents faster than it shows
        // them, so the presented count never proves a rate above the
        // panel's refresh.
        const SDL_DisplayID display = SDL_GetDisplayForWindow(app->window());

        const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(display);

        if (mode != nullptr && mode->refresh_rate > 1.0F) {
            measured = std::min(measured, mode->refresh_rate);
        }

        fps = measured;
        fps_frame_count = 0;
        fps_window_start_ns = now;
    }
}
} // namespace manotete::game::core
