#include "mano/game/core/controller.h"

#include <algorithm>
#include <cstdlib>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include <cstdio>

#include "mano/engine/core/anim.h"
#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/inference/bridge.h"
#include "mano/engine/platform/paths.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/editor/editor.h"
#include "mano/game/net/lobby.h"
#include "mano/game/net/session.h"
#include "mano/game/play/music.h"
#include "mano/game/recording/library.h"
#include "mano/game/recording/paths.h"
#include "mano/game/recording/playback.h"
#include "mano/game/recording/recorder.h"
#include "mano/game/script/package.h"
#include "mano/game/ui/about.h"
#include "mano/game/ui/error_report.h"
#include "mano/game/ui/menu_background.h"
#include "mano/game/ui/recording_manager.h"
#include "mano/game/ui/screen_assets.h"
#include "mano/game/ui/screens.h"

#include "../ui/script_export.h"

namespace mano::game::core {

struct controller::impl : state {};

namespace {

constexpr float transition_speed = 4.0f;

std::unique_ptr<play::music_director> music_director_instance;

play::music_director &music() {
    if (music_director_instance == nullptr) {
        music_director_instance = std::make_unique<play::music_director>();
    }

    return *music_director_instance;
}

void stop_music(core::state &game) {
    if (music_director_instance != nullptr && game.audio != nullptr) {
        music_director_instance->stop(*game.audio);
    }
}

void show_script_message(core::state &game, std::string message) {
    if (game.script_view == nullptr) {
        game.script_view = std::make_unique<ui::script_state>();
    }

    game.script_view->message = std::move(message);
    game.script_view->message_modal.target = 1.0f;
}

void process_script_import(core::state &game, const std::string &path) {
    std::string imported_id;
    script::package_result result;

    try {
        result = script::import_script(*game.data, path, imported_id);
    } catch (const std::exception &) {
        show_script_message(game,
                            std::string(engine::i18n::tr(
                                engine::i18n::key::scriptErrorInvalidPackage)));

        return;
    }

    if (!result.ok) {
        show_script_message(game, result.error);
        return;
    }

    for (std::size_t index = 0; index < game.data->scripts().size(); ++index) {
        if (game.data->scripts()[index].id == imported_id) {
            game.script_editor.script_index = index;
            break;
        }
    }

    show_script_message(
        game, std::string(engine::i18n::tr(engine::i18n::key::scriptImportOk)));
}

void process_script_export(core::state &game, const std::string &path) {
    std::size_t index = game.script_editor.script_index;

    if (game.script_view != nullptr &&
        game.script_view->synced_script != SIZE_MAX) {
        index = game.script_view->synced_script;
    }

    if (index >= game.data->scripts().size()) {
        show_script_message(game, std::string(engine::i18n::tr(
                                      engine::i18n::key::scriptNoSelection)));

        return;
    }

    script::package_result result;

    try {
        result = script::export_script(*game.data, game.data->scripts()[index],
                                       path);
    } catch (const std::exception &) {
        show_script_message(game, std::string(engine::i18n::tr(
                                      engine::i18n::key::scriptErrorSave)));

        return;
    }

    if (!result.ok) {
        ui::pump_file_failures(game);

        if (!game.error_open) {
            show_script_message(game, result.error);
        }

        return;
    }

    show_script_message(
        game, std::string(engine::i18n::tr(engine::i18n::key::scriptExportOk)));
}

void process_dialog_result(core::state &game) {
    if (game.dialog_mutex == nullptr) {
        return;
    }

    std::string path;
    dialog_kind kind = dialog_kind::None;
    SDL_LockMutex(game.dialog_mutex);

    if (!game.dialog_path.empty()) {
        path = std::move(game.dialog_path);
        game.dialog_path.clear();
        kind = game.dialog_type;
        game.dialog_type = dialog_kind::None;
    }

    SDL_UnlockMutex(game.dialog_mutex);

    if (path.empty()) {
        return;
    }

    if (kind == dialog_kind::ScriptImport) {
        process_script_import(game, path);
    } else if (kind == dialog_kind::ScriptExport) {
        process_script_export(game, path);
    } else if (kind == dialog_kind::VideoExport) {
        if (game.script_view != nullptr) {
            game.script_view->video_export.path = path;
        }
    } else if (kind == dialog_kind::MapImport ||
               kind == dialog_kind::CharacterImport) {
        core::start_package_import(game, path, kind);
    } else if (kind == dialog_kind::MapExport ||
               kind == dialog_kind::CharacterExport) {
        core::export_package(game, path, kind);
    } else if (kind == dialog_kind::RecordingImport) {
        if (game.recordings != nullptr) {
            game.recordings->import_package(path);
        }
    } else if (kind == dialog_kind::RecordingExport) {
        if (game.recordings != nullptr) {
            game.recordings->export_package(game.recording_export_index, path);
        }
    } else {
        editor::start_import(game, kind, path.c_str());
    }
}

void SDLCALL dialog_callback(void *userdata, const char *const *filelist,
                             int filter) {
    (void)filter;
    auto *game = static_cast<core::state *>(userdata);

    if (game == nullptr || game->dialog_mutex == nullptr) {
        return;
    }

    const bool failed = filelist == nullptr;

    SDL_LockMutex(game->dialog_mutex);

    if (failed || filelist[0] == nullptr) {
        game->dialog_type = dialog_kind::None;
    } else {
        game->dialog_path = filelist[0];
    }

    SDL_UnlockMutex(game->dialog_mutex);

    // A cancel reports an empty list, so only a NULL list is a real failure and
    // carries the SDL error worth logging.
    if (failed) {
        const char *error = SDL_GetError();

        if (error != nullptr && error[0] != '\0') {
            engine::core::log_warning(engine::i18n::key::logDialogFailed,
                                      error);
        }
    }
}

void SDLCALL save_dialog_callback(void *userdata, const char *const *filelist,
                                  int filter) {
    dialog_callback(userdata, filelist, filter);
}

void store_lobby_settings(core::state &game) {
    game.settings.lobby_host_roles = game.lobby.host_roles;
    game.settings.lobby_roles.clear();

    for (const core::host_role &entry : game.lobby.prepared_roles) {
        engine::core::lobby_role stored;
        stored.character_id = entry.character_id;
        stored.unique = entry.unique;
        game.settings.lobby_roles.push_back(std::move(stored));
    }

    if (game.lobby.room_name[0] == '\0') {
        return;
    }

    game.settings.lobby_room_name = game.lobby.room_name.data();
    game.settings.lobby_capacity = game.lobby.capacity;
    game.settings.lobby_admin_password = game.lobby.admin_password.data();
    game.settings.lobby_port = game.lobby.port;

    if (game.lobby.character_index < game.data->characters().size()) {
        game.settings.lobby_character_id =
            game.data->characters()[game.lobby.character_index].id;
    }

    game.settings.nickname = game.nickname_buffer.data();
}

bool screen_has_session(screen target) {
    return target == screen::JoinGame || target == screen::RoleSelect ||
           target == screen::Loading || target == screen::PlayState;
}

void leave_session_screen(core::state &game, screen from, screen to) {
    if (screen_has_session(from) && !screen_has_session(to)) {
        stop_music(game);
        net::lobby_leave(game);
    }
}

bool is_map_editor_screen(screen target) {
    return target == screen::MapEdit || target == screen::SceneEdit;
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

/** Drops the whole texture cache only while the frame is hidden, because a
    texture destroyed under a screen that still draws it is replaced by the
    renderer's transparent fallback and the frame reads as a flash. */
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

} // namespace

core::state::~state() {
    if (recorder != nullptr) {
        recorder->finish();
        recorder.reset();
    }

    playback.reset();
    menu_background_next.reset();
    menu_background.reset();
    recordings.reset();

    /** The pools join their workers before the job objects die: a worker still
        running reaches into its job directly, and the pools are declared above
        those jobs, so letting them fall out of scope at the end would free the
        jobs first and leave the worker writing into freed memory. */
    tasks.reset();

    online_tasks.reset();
    import_job.reset();
    package_job.reset();
    package_export.reset();

    if (gpu != nullptr && github_icon != engine::gpu::texture_none) {
        gpu->texture_destroy(github_icon);
    }

    if (dialog_mutex != nullptr) {
        SDL_DestroyMutex(dialog_mutex);
    }
}

controller::controller(const config &source) : impl_(std::make_unique<impl>()) {
    core::state &game = *impl_;
    game.app = source.app;
    game.gpu = source.gpu;
    game.ui = source.ui;

    if (game.ui == nullptr) {
        throw std::runtime_error("game requires a UI context");
    }

    game.audio = source.audio;

    game.version =
        !source.version.empty() ? source.version : MANO_PROJECT_VERSION;

    game.current_screen = screen::Menu;
    game.pending_screen = screen::Menu;
    game.transition_alpha = 1.0f;

    game.fps_window_start_ns = SDL_GetTicksNS();
    game.last_frame_ns = game.fps_window_start_ns;

    engine::platform::paths paths;
    game.settings_path = paths.user_join("settings.json");
    game.settings = engine::core::defaults();
    engine::core::load(game.settings, game.settings_path);
    engine::i18n::set_language(game.settings.language);
    game.settings.language = std::string(engine::i18n::language());

    SDL_strlcpy(game.nickname_buffer.data(), game.settings.nickname.c_str(),
                game.nickname_buffer.size());

    game.inference_available = engine::inference::bridge::available();

    game.translation_available =
        engine::inference::bridge::translation_available();

    apply_title(game);

    if (!game.settings.lobby_room_name.empty()) {
        SDL_strlcpy(game.lobby.room_name.data(),
                    game.settings.lobby_room_name.c_str(),
                    game.lobby.room_name.size());
    } else {
        SDL_strlcpy(game.lobby.room_name.data(),
                    engine::i18n::tr(engine::i18n::key::labelRoom).data(),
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

    for (const engine::core::lobby_role &saved : game.settings.lobby_roles) {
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

    game.tasks->submit([recordings_root]() {
        recording::recover_recordings(recordings_root);
    });

    game.recordings->prune_short({});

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

                game.audio->set_listener(scene.position.data(), scene.yaw,
                                         self->info.scene, scene.indoor_echo);
            }

            if (game.audio != nullptr) {
                const int scene_index = self != nullptr ? self->info.scene : -1;

                music().update(game.session->map, scene_index, *game.audio,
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

    const std::uint64_t frame_ns = SDL_GetTicksNS();

    const float delta =
        static_cast<float>(frame_ns - game.last_frame_ns) / 1.0e9f;

    game.last_frame_ns = frame_ns;

    game.ui->begin_frame(width, height, pixel_width, pixel_height, delta);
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

void set_screen(core::state &game, screen target) {
    if (target == game.current_screen) {
        return;
    }

    game.transition_assets.clear();
    game.pending_screen = target;
    game.transition_pending = true;
}

void save_settings(core::state &game) {
    store_lobby_settings(game);
    engine::core::save(game.settings, game.settings_path);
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

std::string absolute_path(core::state &game, const std::string &relative) {
    return game.data->path(relative);
}

void set_dialog_filter(core::state &game, std::string_view filter_key,
                       const char *pattern) {
    game.dialog_filter_name = engine::i18n::tr(filter_key);
    game.dialog_filter_pattern = pattern;
    game.dialog_filter.name = game.dialog_filter_name.c_str();
    game.dialog_filter.pattern = game.dialog_filter_pattern.c_str();
}

bool begin_dialog(core::state &game, dialog_kind kind) {
    SDL_LockMutex(game.dialog_mutex);

    if (game.dialog_type != dialog_kind::None) {
        SDL_UnlockMutex(game.dialog_mutex);
        return false;
    }

    game.dialog_type = kind;
    SDL_UnlockMutex(game.dialog_mutex);
    return true;
}

void open_dialog(core::state &game, dialog_kind kind,
                 std::string_view filter_key, const char *pattern) {
    if (!begin_dialog(game, kind)) {
        return;
    }

    set_dialog_filter(game, filter_key, pattern);

    SDL_ShowOpenFileDialog(dialog_callback, &game, game.app->window(),
                           &game.dialog_filter, 1, nullptr, false);
}

void open_save_dialog(core::state &game, dialog_kind kind,
                      std::string_view filter_key, const char *pattern,
                      const std::string &suggested_name) {
    if (!begin_dialog(game, kind)) {
        return;
    }

    set_dialog_filter(game, filter_key, pattern);

#if defined(_WIN32)
    // SDL treats a bare name as SetFileName only, preserving the last folder.
    const char *default_location = suggested_name.c_str();
#else
    (void)suggested_name;
    const char *default_location = nullptr;
#endif

    SDL_ShowSaveFileDialog(save_dialog_callback, &game, game.app->window(),
                           &game.dialog_filter, 1, default_location);
}

} // namespace mano::game::core
