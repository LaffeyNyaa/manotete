#include "manotete/game/core/game.h"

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
#include "manotete/game/core/game_core.h"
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
namespace {
constexpr std::string_view settings_file_name = "settings.json";
} // namespace

game::game() : impl_(std::make_unique<game_core>(*this)) {}

game::~game() { impl_->shutdown(); }

void game::configure(const config &source) {
    impl_->configure_runtime(source);
    impl_->setup_saved_state();
    impl_->start_services(source);
    impl_->apply_window_mode();
}

void game::handle_event(const SDL_Event &event) { impl_->handle_event(event); }

void game::update(const engine::platform::frame &window) {
    impl_->update(window);
}

void game::draw(const engine::platform::frame &frame) { impl_->draw(frame); }

void game::draw_menu() { impl_->screens_ui.draw_menu(); }

void game::draw_settings() { impl_->screens_ui.draw_settings(); }

void game::draw_about() { impl_->screens_ui.draw_about(); }

void game::draw_character_list() { impl_->screens_ui.draw_character_list(); }

void game::draw_character_edit() { impl_->editors_ui.draw_character_edit(); }

void game::draw_map_list() { impl_->screens_ui.draw_map_list(); }

void game::draw_map_edit() { impl_->editors_ui.draw_map_edit(); }

void game::draw_scene_edit() { impl_->editors_ui.draw_scene_edit(); }

void game::draw_script_list() { impl_->script_ui.draw_script_list(); }

void game::draw_script_edit() { impl_->script_ui.draw_script_edit(); }

void game::draw_new() { impl_->lobby_ui.draw_new(); }

void game::draw_join() { impl_->lobby_ui.draw_join(); }

void game::draw_role_select() { impl_->lobby_ui.draw_role_select(); }

void game::draw_loading() { impl_->lobby_ui.draw_loading(); }

void game::draw_play() {
    if (!play_screen_active() || ui() == nullptr) {
        ui::play_view::close_return_menu_confirmation(*this);
        return;
    }

    if (recordings().play_loading()) {
        ui::play_view::draw_play_loading(ui()->frame());
        return;
    }

    if (active_play_room() == nullptr) {
        ui::play_view::close_return_menu_confirmation(*this);
        return;
    }

    if (screens().pending_screen() != screens().current_screen()) {
        ui::play_view::close_return_menu_confirmation(*this);
    }

    if (impl_->play_view == nullptr) {
        impl_->play_view = std::make_unique<ui::play_view>();
    }

    impl_->play_view->draw(*this);
}

void game::draw_recording_manager() {
    impl_->lobby_ui.draw_recording_manager();
}

void game::draw_overlays() { impl_->screens_ui.draw_overlays(); }

ui::screen_host &game::screens_ui() { return impl_->screens_ui; }

const ui::screen_host &game::screens_ui() const { return impl_->screens_ui; }

ui::editor_host &game::editors_ui() { return impl_->editors_ui; }

const ui::editor_host &game::editors_ui() const { return impl_->editors_ui; }

ui::script_editor_host &game::script_ui() { return impl_->script_ui; }

const ui::script_editor_host &game::script_ui() const {
    return impl_->script_ui;
}

ui::script_work_host &game::script_work_ui() { return impl_->script_work_ui; }

const ui::script_work_host &game::script_work_ui() const {
    return impl_->script_work_ui;
}

ui::lobby_host &game::lobby_ui() { return impl_->lobby_ui; }

const ui::lobby_host &game::lobby_ui() const { return impl_->lobby_ui; }

void game::set_screen(screen target) { impl_->screens.set_screen(target); }

void game::dispatch_screen() { impl_->screens.dispatch(); }

void game::update_transition() {
    impl_->screens.update_transition(impl_->ui->frame().metrics().dt());
}

void game::release_pending_assets() { impl_->screens.release_pending_assets(); }

void game::stop_music() {
    if (impl_->music != nullptr && impl_->audio != nullptr) {
        impl_->music->stop(*impl_->audio);
    }
}

void game::save_settings() {
    impl_->lobby.store_to_settings(impl_->settings, impl_->data->characters(),
                                   impl_->nickname_buffer.data());

    settings_io::save(impl_->settings, impl_->settings_path);
}

bool game::load_settings_and_store() {
    engine::platform::paths paths;

    impl_->data = std::make_unique<data::store>(paths.user());
    impl_->settings_path = paths.user_join(settings_file_name);
    impl_->settings = core::defaults();
    settings_io::load(impl_->settings, impl_->settings_path);

    engine::i18n::locale::set_language(impl_->settings.language);
    impl_->settings.language = std::string(engine::i18n::locale::language());

    bool renamed = false;

    for (const auto &[old_id, new_id] :
         impl_->data->load_renames().characters) {
        renamed = remap_lobby_character(old_id, new_id) || renamed;
    }

    return renamed;
}

void game::load_user_data() {
    if (load_settings_and_store()) {
        settings_io::save(impl_->settings, impl_->settings_path);
    }
}

bool game::remap_lobby_character(std::string_view old_id,
                                 std::string_view new_id) {
    return impl_->lobby.remap_lobby_character(old_id, new_id, impl_->settings);
}

void game::apply_title() {
    const std::string title(engine::i18n::tr(engine::i18n::key::gameTitle));
    SDL_SetWindowTitle(impl_->app->window(), title.c_str());
}

void game::apply_display_mode(int display_mode) {
    const bool fullscreen = display_mode == 0;

    if (fullscreen == impl_->fullscreen) {
        return;
    }

    impl_->fullscreen = fullscreen;
    SDL_SetWindowFullscreen(impl_->app->window(), fullscreen);
}

std::string game::absolute_path(const std::string &relative) const {
    return impl_->data->path(relative);
}

void game::open_dialog(dialog_kind kind, std::string_view filter_key,
                       std::string_view pattern) {
    impl_->dialogs.open_dialog(kind, filter_key, pattern);
}

void game::open_save_dialog(dialog_kind kind, std::string_view filter_key,
                            std::string_view pattern,
                            const std::string &suggested_name) {
    impl_->dialogs.open_save_dialog(kind, filter_key, pattern, suggested_name);
}

void game::show_error(std::string title, std::string message) {
    impl_->dialogs.show_error(std::move(title), std::move(message));
}

void game::process_dialog_result() { impl_->dialogs.process_dialog_result(); }

void game::close_package_modal() { impl_->packages.close_modal(); }

void game::confirm_package_overwrite() { impl_->packages.confirm_overwrite(); }

void game::start_package_import(const std::string &path, dialog_kind kind) {
    impl_->packages.start_import(path, kind);
}

void game::poll_package_import() { impl_->packages.poll_import(); }

void game::poll_package_export() { impl_->packages.poll_export(); }

void game::export_package(const std::string &path, dialog_kind kind) {
    impl_->packages.export_package(path, kind);
}

void game::import_script_package(const std::string &path) {
    impl_->packages.import_script_package(path);
}

void game::export_script_package(const std::string &path) {
    impl_->packages.export_script_package(path);
}

void game::poll_script_package() { impl_->packages.poll_script_package(); }

void game::clear_departed_screen_dialogs() {
    impl_->return_menu_confirm_open = false;
    impl_->return_menu_confirm_alpha = 0.0F;
    impl_->delete_confirm_open = false;
    impl_->delete_type = delete_kind::None;
    impl_->delete_index = 0;

    if (impl_->packages.active_modal() == package_modal::Message ||
        impl_->packages.active_modal() == package_modal::Import) {
        impl_->packages.close_modal();
    }

    if (impl_->packages.active_modal() == package_modal::None) {
        impl_->packages.message().clear();
        impl_->packages.overwrite_text().clear();
    }

    const auto reset_dialog = [](ui::fade &value) { value.reset(); };

    if (impl_->editor_view != nullptr) {
        ui::card_list_state &view = *impl_->editor_view;

        reset_dialog(view.delete_modal);
        reset_dialog(view.import_modal);
        reset_dialog(view.overwrite_modal);
        reset_dialog(view.message_modal);

        view.import_text.clear();
        view.overwrite_text.clear();
        view.message_text.clear();
    }

    if (impl_->character_view != nullptr) {
        ui::character_state &view = *impl_->character_view;

        reset_dialog(view.expression_modal);
        reset_dialog(view.terms_modal);
        reset_dialog(view.delete_modal);
        reset_dialog(view.package_message_modal);

        view.package_message_text.clear();
    }

    if (impl_->map_view != nullptr) {
        ui::map_state &view = *impl_->map_view;

        reset_dialog(view.context_menu);
        reset_dialog(view.delete_modal);
        reset_dialog(view.music_modal);
        reset_dialog(view.package_message_modal);

        view.package_message_text.clear();
    }

    if (impl_->scene_view != nullptr) {
        reset_dialog(impl_->scene_view->adjacent_modal);
    }

    if (impl_->join_view != nullptr) {
        ui::join_state &view = *impl_->join_view;

        reset_dialog(view.add_modal);
        reset_dialog(view.delete_modal);

        view.add_error.clear();
        view.add_address.clear();
        view.add_focus = false;
        view.delete_text.clear();
        view.refreshed = false;
        view.leave_pending = false;
        view.click_timer = 0.0F;
        view.click_index = std::nullopt;
    }
}

void game::begin_session_recording() {
    impl_->recordings.begin_session_recording();
}

void game::end_session_recording() {
    impl_->recordings.end_session_recording();
}

void game::start_recording_playback(const std::string &directory) {
    impl_->recordings.start_playback(directory);
}

void game::stop_recording_playback() { impl_->recordings.stop_playback(); }

void game::request_replay_seek(double seconds) {
    impl_->recordings.request_seek(seconds);
}

void game::request_replay_pause_toggle() { impl_->recordings.toggle_pause(); }

void game::update_recording_flow() {
    impl_->recordings.update();
    impl_->backdrop.update_cleanup();
    impl_->backdrop.update();
}

play::room *game::active_play_room() { return impl_->active_room; }

play::driver *game::active_play_driver() { return impl_->active_driver; }

void game::set_active_play(play::room *room, play::driver *driver) {
    impl_->active_room = room;
    impl_->active_driver = driver;
}

bool game::play_screen_active() const {
    const screen current = impl_->screens.current_screen();
    return current == screen::PlayState || current == screen::Replay;
}

void game::refresh_menu_background() { impl_->backdrop.refresh(); }

void game::update_menu_background() { impl_->backdrop.update(); }

void game::stop_menu_background() { impl_->backdrop.stop(); }

void game::draw_menu_background() { impl_->backdrop.draw(); }

void game::close_served_room(std::string_view reason_key) {
    net::session *current = impl_->session.get();

    if (current == nullptr || current->context().server_state == nullptr) {
        return;
    }

    current->context().server_state->close_room(reason_key);
}

screen_router &game::screens() { return impl_->screens; }

const screen_router &game::screens() const { return impl_->screens; }

dialog_host &game::dialogs() { return impl_->dialogs; }

const dialog_host &game::dialogs() const { return impl_->dialogs; }

package_flow &game::packages() { return impl_->packages; }

const package_flow &game::packages() const { return impl_->packages; }

menu_backdrop &game::backdrop() { return impl_->backdrop; }

const menu_backdrop &game::backdrop() const { return impl_->backdrop; }

recording_flow &game::recordings() { return impl_->recordings; }

const recording_flow &game::recordings() const { return impl_->recordings; }

lobby_form &game::lobby() { return impl_->lobby; }

const lobby_form &game::lobby() const { return impl_->lobby; }

engine::platform::app *game::app() const { return impl_->app; }

engine::gpu::renderer *game::gpu() const { return impl_->gpu; }

engine::ui::context *game::ui() const { return impl_->ui; }

engine::media::audio *game::audio() const { return impl_->audio; }

assets::cache *game::assets() const { return impl_->assets.get(); }

data::store *game::data() const { return impl_->data.get(); }

play::music_arbitrator *game::music_arbitrator() const {
    return impl_->music_arbitrator.get();
}

play::music_director *game::music() const { return impl_->music.get(); }

net::session *game::session() const { return impl_->session.get(); }

void game::set_server_browser(std::unique_ptr<net::server_browser> value) {
    impl_->server_browser = std::move(value);
}

void game::set_session(std::unique_ptr<net::session> value) {
    impl_->session = std::move(value);
}

net::server_browser *game::server_browser() const {
    return impl_->server_browser.get();
}

play::net_driver *game::session_driver() const {
    return impl_->session_driver.get();
}

std::unique_ptr<play::net_driver> &game::session_driver_slot() {
    return impl_->session_driver;
}

void game::set_session_driver(std::unique_ptr<play::net_driver> value) {
    impl_->session_driver = std::move(value);
}

engine::core::task_pool *game::tasks() const { return impl_->tasks.get(); }

engine::core::task_pool *game::online_tasks() const {
    return impl_->online_tasks.get();
}

editor::import_job *game::import_job() const { return impl_->import_job.get(); }

void game::set_import_job(std::unique_ptr<editor::import_job> value) {
    impl_->import_job = std::move(value);
}

std::unique_ptr<editor::import_job> game::take_import_job() {
    return std::move(impl_->import_job);
}

ui::voice_preview *game::preset_voice_preview() const {
    return impl_->preset_voice_preview.get();
}

std::shared_ptr<ui::script_voice::job_manager> game::script_voice_jobs() const {
    return impl_->script_voice_jobs;
}

void game::set_script_voice_jobs(
    std::shared_ptr<ui::script_voice::job_manager> value) {
    impl_->script_voice_jobs = std::move(value);
}

std::unique_ptr<ui::settings_state> &game::settings_view_slot() {
    return impl_->settings_view;
}

std::unique_ptr<ui::join_state> &game::join_view_slot() {
    return impl_->join_view;
}

std::unique_ptr<ui::new_game_state> &game::new_view_slot() {
    return impl_->new_view;
}

std::unique_ptr<ui::role_select_state> &game::role_view_slot() {
    return impl_->role_view;
}

std::unique_ptr<ui::card_list_state> &game::editor_view_slot() {
    return impl_->editor_view;
}

std::unique_ptr<ui::character_state> &game::character_view_slot() {
    return impl_->character_view;
}

std::unique_ptr<ui::map_state> &game::map_view_slot() {
    return impl_->map_view;
}

std::unique_ptr<ui::scene_state> &game::scene_view_slot() {
    return impl_->scene_view;
}

std::unique_ptr<ui::play_view> &game::play_view_slot() {
    return impl_->play_view;
}

std::unique_ptr<ui::recording_manager_state> &game::recording_view_slot() {
    return impl_->recording_view;
}

ui::settings_state *game::settings_view() const {
    return impl_->settings_view.get();
}

ui::join_state *game::join_view() const { return impl_->join_view.get(); }

ui::new_game_state *game::new_view() const { return impl_->new_view.get(); }

ui::role_select_state *game::role_view() const {
    return impl_->role_view.get();
}

ui::card_list_state *game::editor_view() const {
    return impl_->editor_view.get();
}

ui::character_state *game::character_view() const {
    return impl_->character_view.get();
}

ui::map_state *game::map_view() const { return impl_->map_view.get(); }

ui::scene_state *game::scene_view() const { return impl_->scene_view.get(); }

ui::script_state *game::script_view() const { return impl_->script_view.get(); }

ui::play_view *game::play_view() const { return impl_->play_view.get(); }

void game::set_play_view(std::unique_ptr<ui::play_view> value) {
    impl_->play_view = std::move(value);
}

ui::overlay_state *game::overlays() const { return impl_->overlays.get(); }

std::unique_ptr<ui::overlay_state> &game::overlays_slot() {
    return impl_->overlays;
}

ui::recording_manager_state *game::recording_view() const {
    return impl_->recording_view.get();
}

std::unique_ptr<ui::script_state> &game::script_view_slot() {
    return impl_->script_view;
}

void game::set_script_view(std::unique_ptr<ui::script_state> value) {
    impl_->script_view = std::move(value);
}

struct settings &game::settings() { return impl_->settings; }

const struct settings &game::settings() const { return impl_->settings; }

const std::string &game::settings_path() const { return impl_->settings_path; }

const std::string &game::version() const { return impl_->version; }

ui::about_state &game::about() { return impl_->about; }

character_editor_state &game::character_editor() {
    return impl_->character_editor;
}

map_editor_state &game::map_editor() { return impl_->map_editor; }

script_editor_state &game::script_editor() { return impl_->script_editor; }

const script_editor_state &game::script_editor() const {
    return impl_->script_editor;
}

std::array<char, net::name_capacity> &game::nickname_buffer() {
    return impl_->nickname_buffer;
}

std::unordered_map<engine::ui::widget_id, std::string> &game::field_texts() {
    return impl_->field_texts;
}

std::size_t &game::delete_index() { return impl_->delete_index; }

delete_kind &game::delete_type() { return impl_->delete_type; }

bool &game::delete_confirm_open() { return impl_->delete_confirm_open; }

bool game::delete_confirm_open() const { return impl_->delete_confirm_open; }

float &game::return_menu_confirm_alpha() {
    return impl_->return_menu_confirm_alpha;
}

bool &game::return_menu_confirm_open() {
    return impl_->return_menu_confirm_open;
}

float &game::import_phase() { return impl_->import_phase; }

bool &game::language_changed() { return impl_->language_changed; }

bool &game::translation_available() { return impl_->translation_available; }

bool game::translation_available() const {
    return impl_->translation_available;
}

bool &game::fullscreen() { return impl_->fullscreen; }

std::uint64_t &game::fps_window_start_ns() {
    return impl_->fps_window_start_ns;
}

std::uint64_t &game::last_frame_ns() { return impl_->last_frame_ns; }

float &game::fps() { return impl_->fps; }

std::uint32_t &game::fps_frame_count() { return impl_->fps_frame_count; }

engine::gpu::texture_id &game::github_icon() { return impl_->github_icon; }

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
