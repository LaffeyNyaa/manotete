#ifndef MANOTETE_GAME_CORE_GAME_H
#define MANOTETE_GAME_CORE_GAME_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/ui/about.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::assets {
class cache;
} // namespace manotete::game::assets

namespace manotete::game::editor {
struct import_job;
} // namespace manotete::game::editor

namespace manotete::game::net {
struct playable_role;
enum class server_edit : std::uint8_t;
class server_browser;
class session;
} // namespace manotete::game::net

namespace manotete::game::play {
struct driver;
class music_arbitrator;
class music_director;
class net_driver;
struct room;
} // namespace manotete::game::play

namespace manotete::game::ui {
class editor_host;
class lobby_host;
class screen_host;
class script_editor_host;
class script_work_host;
class voice_preview;

struct recording_manager_state;

namespace script_voice {
struct job_manager;
} // namespace script_voice
} // namespace manotete::game::ui

namespace manotete::game::core {
class game_core;
enum class delete_kind : std::uint8_t {
    None = 0,
    Character,
    Map,
    Expression,
    Scene,
};

struct character_editor_state {
    std::size_t character_index = 0;
    bool expression_modal_open = false;
    bool expression_is_new = false;
    std::size_t expression_index = 0;
    std::array<char, data::name_capacity> expression_name{};
    std::array<char, data::path_capacity> expression_sprite{};

    /// Framing the modal edits for this one expression; unchecked means the
    /// sprite draws as a humanoid bust.
    bool expression_non_humanoid = false;

    bool terms_modal_open = false;
    std::vector<data::term> terms_snapshot;
    std::array<char, message_capacity> message{};

    /// The preset modal edits the character's presets in place, so the list it
    /// opened with is kept for a cancel rollback.
    bool presets_modal_open = false;

    std::vector<data::preset> presets_snapshot;

    /// The preset voices written while the modal was open, deleted again on
    /// cancel and when a confirm leaves them unreferenced.
    std::vector<std::string> presets_created_voices;

    /// The name of the preset the running voice import belongs to, so deleting
    /// or reordering presets cannot bind the voice to another one.
    std::string preset_voice_target;

    std::array<char, message_capacity> presets_message{};

    /// The voice configuration dialog edits the character's sample and Fish
    /// reference in place, so both values are kept for a cancel rollback.
    bool tone_modal_open = false;

    std::string tone_voice_snapshot;
    std::string tone_fish_snapshot;
};

struct map_editor_state {
    std::size_t map_index = 0;

    /// Storey the canvas displays; empty before a floor is picked.
    std::optional<float> floor_y;

    float zoom = 1.0F;
    float zoom_shown = 1.0F;
    float zoom_anchor_x = 0.0F;
    float zoom_anchor_y = 0.0F;
    float pan_x = 40.0F;
    float pan_y = 40.0F;
    bool panning = false;
    float drag_mouse_x = 0.0F;
    float drag_mouse_y = 0.0F;
    bool context_menu_open = false;
    float context_menu_x = 0.0F;
    float context_menu_y = 0.0F;
    float context_world_x = 0.0F;
    float context_world_z = 0.0F;

    /// The scene the context menu opened on; empty for an empty canvas.
    std::optional<int> context_scene_index;

    bool music_modal_open = false;

    /// The track previewed from the music modal; empty when nothing plays.
    std::optional<std::size_t> music_preview_index;

    std::size_t scene_index = 0;
    bool adjacent_add_open = false;
    std::size_t adjacent_add_index = 0;

    /// The last storey browsed in each map, kept for this run only.
    std::unordered_map<std::string, float> floor_memory;

    std::array<char, message_capacity> message{};
};

struct script_editor_state {
    std::size_t script_index = 0;
    std::array<char, message_capacity> message{};
};

/// Index of the storey the map editor opens on: `remembered` when the map still
/// has that storey, otherwise the first one; empty when the map has no
/// storey.
std::optional<std::size_t>
remembered_floor_index(const std::vector<float> &floors,
                       std::optional<float> remembered);

/// Builds a safe package file name from an entity name and id.
/// @param name Display name of the entity.
/// @param id Folder id of the entity.
/// @param extension Package file extension.
/// @return A sanitized file name.
/// @throws std::bad_alloc when building the name allocates.
std::string package_export_filename(const std::string &name,
                                    const std::string &id,
                                    std::string_view extension);

/// Everything one running game instance owns; all mutations go through its
/// member functions or those of its composed subcomponents.
class game {
  public:
    struct config {
        engine::platform::app *app = nullptr;
        engine::gpu::renderer *gpu = nullptr;
        engine::ui::context *ui = nullptr;
        engine::media::audio *audio = nullptr;
        std::string version;
    };

    game();

    ~game();
    game(const game &) = delete;
    game &operator=(const game &) = delete;
    game(game &&) = delete;
    game &operator=(game &&) = delete;

    /// Wires the window, renderer, UI, audio and version, then loads saved
    /// state and starts the background services.
    /// @param source External engine services owned by the app.
    /// @throws std::runtime_error when no UI context was supplied;
    ///         std::bad_alloc or std::runtime_error on startup I/O.
    void configure(const config &source);

    void handle_event(const SDL_Event &event);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update(const engine::platform::frame &window);

    void draw(const engine::platform::frame &frame);

    void draw_menu();
    void draw_settings();
    void draw_about();
    void draw_character_list();
    void draw_character_edit();
    void draw_map_list();
    void draw_map_edit();
    void draw_scene_edit();
    void draw_script_list();
    void draw_script_edit();
    void draw_new();
    void draw_join();
    void draw_role_select();
    void draw_loading();
    void draw_play();
    void draw_recording_manager();
    void draw_overlays();

    void set_screen(screen target);
    void dispatch_screen();
    void update_transition();
    void release_pending_assets();

    /// Closes all play layers and stops the history voice they started.
    /// @return Whether a layer consumed the navigation action.
    /// @throws std::runtime_error when stopping the history voice fails;
    ///         std::bad_alloc when clearing layers allocates.
    bool close_play_layers();

    /// Releases everything the play screen holds, including its history voice.
    /// @throws std::runtime_error when stopping the history voice fails;
    ///         std::bad_alloc on allocation.
    void reset_play();

    /// Stops the track this game started, leaving a preview that took the
    /// output over alone.
    /// @throws std::runtime_error when stopping the audio device fails.
    void stop_music();

    void save_settings();

    /// Opens the store and loads the saved options, applying the saved language
    /// and following character folders the load renamed; true when a saved
    /// lobby choice followed a renamed folder, so the caller must save
    /// settings again.
    /// @return Whether a saved lobby reference followed a folder rename.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    [[nodiscard]] bool load_settings_and_store();

    /// Loads settings and store, persisting any rename remap.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void load_user_data();

    /// Redirects the saved lobby character and prepared roles to a character
    /// whose folder id changed.
    /// @param old_id Folder id before the rename.
    /// @param new_id Folder id after the rename.
    /// @return Whether a saved reference was changed.
    /// @throws std::bad_alloc when replacing an id allocates.
    bool remap_lobby_character(std::string_view old_id,
                               std::string_view new_id);

    void apply_title();
    void apply_display_mode(int display_mode);
    [[nodiscard]] std::string absolute_path(const std::string &relative) const;

    void open_dialog(dialog_kind kind, std::string_view filter_key,
                     std::string_view pattern);

    void open_save_dialog(dialog_kind kind, std::string_view filter_key,
                          std::string_view pattern,
                          const std::string &suggested_name = {});

    /// @throws std::bad_alloc or std::runtime_error when queueing or showing
    /// the error.
    void show_error(std::string title, std::string message);

    void process_dialog_result();

    void close_package_modal();
    void confirm_package_overwrite();
    void start_package_import(const std::string &path, dialog_kind kind);
    void poll_package_import();
    void poll_package_export();
    void export_package(const std::string &path, dialog_kind kind);

    /// @throws std::bad_alloc or std::runtime_error on allocation or package
    /// I/O.
    void import_script_package(const std::string &path);

    /// @throws std::bad_alloc or std::runtime_error on allocation or package
    /// I/O.
    void export_script_package(const std::string &path);

    void poll_script_package();

    void enter_character_list();
    void enter_map_list();
    [[nodiscard]] data::character *current_character();
    [[nodiscard]] data::map *current_map();
    [[nodiscard]] data::scene *current_scene();

    [[nodiscard]] engine::gpu::texture_id
    resolve_texture(std::string_view relative) const;

    void forget_texture(const std::string &relative) const;
    void execute_delete();

    /// @throws std::bad_alloc or std::runtime_error on allocation or import
    /// I/O.
    void start_import(dialog_kind kind, std::string_view path);

    void poll_import();

    [[nodiscard]] std::vector<net::playable_role> playable_roles() const;
    void enter_room() const;
    [[nodiscard]] bool claim_role(const net::playable_role &role) const;
    [[nodiscard]] bool observe_room() const;
    bool start_host();
    bool start_join();
    void lobby_leave();
    void lobby_enter_new();
    void lobby_enter_join();
    void refresh_saved_servers();
    void stop_server_browser();
    void poll_server_browser();
    net::server_edit add_saved_server(std::string_view address);
    bool remove_saved_server(std::size_t index);
    void set_server_browser(std::unique_ptr<net::server_browser> value);
    void clear_departed_screen_dialogs();

    /// @throws std::bad_alloc or std::runtime_error on allocation or recording
    /// I/O.
    void begin_session_recording();

    void end_session_recording();
    void start_recording_playback(const std::string &directory);
    void stop_recording_playback();
    void request_replay_seek(double seconds);
    void request_replay_pause_toggle();
    void update_recording_flow();

    [[nodiscard]] play::room *active_play_room();
    [[nodiscard]] play::driver *active_play_driver();
    void set_active_play(play::room *room, play::driver *driver);
    [[nodiscard]] bool play_screen_active() const;

    void refresh_menu_background();
    void update_menu_background();
    void stop_menu_background();
    void draw_menu_background();

    /// Tells every guest why the served room is going away before the session
    /// is torn down, because only a closed socket would reach them afterwards.
    /// @param reason_key Localization key of the disconnection reason.
    void close_served_room(std::string_view reason_key);

    [[nodiscard]] ui::screen_host &screens_ui();
    [[nodiscard]] const ui::screen_host &screens_ui() const;
    [[nodiscard]] ui::editor_host &editors_ui();
    [[nodiscard]] const ui::editor_host &editors_ui() const;
    [[nodiscard]] ui::script_editor_host &script_ui();
    [[nodiscard]] const ui::script_editor_host &script_ui() const;
    [[nodiscard]] ui::script_work_host &script_work_ui();
    [[nodiscard]] const ui::script_work_host &script_work_ui() const;
    [[nodiscard]] ui::lobby_host &lobby_ui();
    [[nodiscard]] const ui::lobby_host &lobby_ui() const;

    [[nodiscard]] screen_router &screens();
    [[nodiscard]] const screen_router &screens() const;
    [[nodiscard]] dialog_host &dialogs();
    [[nodiscard]] const dialog_host &dialogs() const;
    [[nodiscard]] package_flow &packages();
    [[nodiscard]] const package_flow &packages() const;
    [[nodiscard]] menu_backdrop &backdrop();
    [[nodiscard]] const menu_backdrop &backdrop() const;
    [[nodiscard]] recording_flow &recordings();
    [[nodiscard]] const recording_flow &recordings() const;
    [[nodiscard]] lobby_form &lobby();
    [[nodiscard]] const lobby_form &lobby() const;

    [[nodiscard]] engine::platform::app *app() const;
    [[nodiscard]] engine::gpu::renderer *gpu() const;
    [[nodiscard]] engine::ui::context *ui() const;
    [[nodiscard]] engine::media::audio *audio() const;
    [[nodiscard]] assets::cache *assets() const;
    [[nodiscard]] data::store *data() const;
    [[nodiscard]] play::music_arbitrator *music_arbitrator() const;
    [[nodiscard]] play::music_director *music() const;
    [[nodiscard]] net::session *session() const;
    void set_session(std::unique_ptr<net::session> value);
    [[nodiscard]] net::server_browser *server_browser() const;
    [[nodiscard]] play::net_driver *session_driver() const;
    [[nodiscard]] std::unique_ptr<play::net_driver> &session_driver_slot();
    void set_session_driver(std::unique_ptr<play::net_driver> value);
    [[nodiscard]] engine::core::task_pool *tasks() const;
    [[nodiscard]] engine::core::task_pool *online_tasks() const;
    [[nodiscard]] editor::import_job *import_job() const;
    void set_import_job(std::unique_ptr<editor::import_job> value);

    /// Transfers the active import job to the caller, leaving the slot empty.
    /// @return The active job, or null while none is running.
    [[nodiscard]] std::unique_ptr<editor::import_job> take_import_job();

    [[nodiscard]] ui::voice_preview *preset_voice_preview() const;

    [[nodiscard]] std::shared_ptr<ui::script_voice::job_manager>
    script_voice_jobs() const;

    void
    set_script_voice_jobs(std::shared_ptr<ui::script_voice::job_manager> value);

    [[nodiscard]] std::unique_ptr<ui::settings_state> &settings_view_slot();
    [[nodiscard]] std::unique_ptr<ui::join_state> &join_view_slot();
    [[nodiscard]] std::unique_ptr<ui::new_game_state> &new_view_slot();
    [[nodiscard]] std::unique_ptr<ui::role_select_state> &role_view_slot();
    [[nodiscard]] std::unique_ptr<ui::card_list_state> &editor_view_slot();
    [[nodiscard]] std::unique_ptr<ui::character_state> &character_view_slot();
    [[nodiscard]] std::unique_ptr<ui::map_state> &map_view_slot();
    [[nodiscard]] std::unique_ptr<ui::scene_state> &scene_view_slot();
    [[nodiscard]] std::unique_ptr<ui::play_view> &play_view_slot();

    [[nodiscard]] std::unique_ptr<ui::recording_manager_state> &
    recording_view_slot();

    [[nodiscard]] ui::settings_state *settings_view() const;
    [[nodiscard]] ui::join_state *join_view() const;
    [[nodiscard]] ui::new_game_state *new_view() const;
    [[nodiscard]] ui::role_select_state *role_view() const;
    [[nodiscard]] ui::card_list_state *editor_view() const;
    [[nodiscard]] ui::character_state *character_view() const;
    [[nodiscard]] ui::map_state *map_view() const;
    [[nodiscard]] ui::scene_state *scene_view() const;
    [[nodiscard]] ui::script_state *script_view() const;
    [[nodiscard]] ui::play_view *play_view() const;
    void set_play_view(std::unique_ptr<ui::play_view> value);
    [[nodiscard]] ui::overlay_state *overlays() const;
    [[nodiscard]] std::unique_ptr<ui::overlay_state> &overlays_slot();
    [[nodiscard]] ui::recording_manager_state *recording_view() const;
    [[nodiscard]] std::unique_ptr<ui::script_state> &script_view_slot();
    void set_script_view(std::unique_ptr<ui::script_state> value);

    [[nodiscard]] struct settings &settings();
    [[nodiscard]] const struct settings &settings() const;
    [[nodiscard]] const std::string &settings_path() const;
    [[nodiscard]] const std::string &version() const;
    [[nodiscard]] ui::about_state &about();
    [[nodiscard]] character_editor_state &character_editor();
    [[nodiscard]] map_editor_state &map_editor();
    [[nodiscard]] script_editor_state &script_editor();
    [[nodiscard]] const script_editor_state &script_editor() const;
    [[nodiscard]] std::array<char, net::name_capacity> &nickname_buffer();

    [[nodiscard]] std::unordered_map<engine::ui::widget_id, std::string> &
    field_texts();

    [[nodiscard]] std::size_t &delete_index();
    [[nodiscard]] delete_kind &delete_type();
    [[nodiscard]] bool &delete_confirm_open();
    [[nodiscard]] bool delete_confirm_open() const;
    [[nodiscard]] float &return_menu_confirm_alpha();
    [[nodiscard]] bool &return_menu_confirm_open();
    [[nodiscard]] float &import_phase();
    [[nodiscard]] bool &language_changed();
    [[nodiscard]] bool &translation_available();
    [[nodiscard]] bool translation_available() const;
    [[nodiscard]] bool &fullscreen();
    [[nodiscard]] std::uint64_t &fps_window_start_ns();
    [[nodiscard]] std::uint64_t &last_frame_ns();
    [[nodiscard]] float &fps();
    [[nodiscard]] std::uint32_t &fps_frame_count();
    [[nodiscard]] engine::gpu::texture_id &github_icon();

  private:
    std::unique_ptr<game_core> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_GAME_H
