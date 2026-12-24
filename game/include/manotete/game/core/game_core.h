#ifndef MANOTETE_GAME_CORE_GAME_CORE_H
#define MANOTETE_GAME_CORE_GAME_CORE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/recording/library.h"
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
/// The single-TU implementation block of `game`, composed of its runtime
/// sub-clusters and owned by `game` through a Pimpl.
class game_core {
  public:
    game &owner;
    engine::platform::app *app = nullptr;
    engine::gpu::renderer *gpu = nullptr;
    engine::ui::context *ui = nullptr;
    engine::media::audio *audio = nullptr;
    std::string settings_path;
    std::string version;

    std::unique_ptr<ui::settings_state> settings_view;
    std::unique_ptr<ui::join_state> join_view;
    std::unique_ptr<ui::new_game_state> new_view;
    std::unique_ptr<ui::role_select_state> role_view;
    std::unique_ptr<ui::card_list_state> editor_view;
    std::unique_ptr<ui::character_state> character_view;
    std::unique_ptr<ui::map_state> map_view;
    std::unique_ptr<ui::scene_state> scene_view;
    std::unique_ptr<ui::script_state> script_view;
    std::unique_ptr<ui::play_view> play_view;
    std::unique_ptr<ui::overlay_state> overlays;
    std::unique_ptr<ui::recording_manager_state> recording_view;

    /// The room the play screen draws and the actions it sends, pointing at
    /// the live session or the recording playback; refreshed every frame.
    play::room *active_room = nullptr;

    play::driver *active_driver = nullptr;

    /// The one music owner of this game instance; every screen that starts or
    /// stops audio goes through it so an owner change never cuts a track.
    std::unique_ptr<play::music_arbitrator> music_arbitrator;

    std::unique_ptr<play::music_director> music;

    std::unique_ptr<assets::cache> assets;
    std::unique_ptr<data::store> data;
    std::unique_ptr<net::session> session;

    /// Probes the saved servers for the join screen; idle outside that screen.
    std::unique_ptr<net::server_browser> server_browser;

    /// The live session wrapped as the play driver, so no screen builds a
    /// network message; rebuilt whenever the room is replaced.
    std::unique_ptr<play::net_driver> session_driver;

    std::size_t delete_index = 0;
    delete_kind delete_type = delete_kind::None;
    bool delete_confirm_open = false;
    std::uint64_t fps_window_start_ns = 0;
    std::uint64_t last_frame_ns = 0;
    float fps = 0.0F;
    std::uint32_t fps_frame_count = 0;
    float import_phase = 0.0F;
    float return_menu_confirm_alpha = 0.0F;
    bool return_menu_confirm_open = false;
    bool language_changed = false;
    bool translation_available = false;
    bool fullscreen = false;
    std::array<char, net::name_capacity> nickname_buffer{};
    engine::gpu::texture_id github_icon = engine::gpu::texture_none;

    /// The editable text of fixed-length field buffers, keyed by widget id and
    /// held between frames so drawing a field never rebuilds its string; each
    /// game instance owns its own, so no test's fields leak into another.
    std::unordered_map<engine::ui::widget_id, std::string> field_texts;

    /// The About page keeps its view state by value, so entering it needs no
    /// per-screen allocation.
    ui::about_state about;

    character_editor_state character_editor;
    script_editor_state script_editor;
    map_editor_state map_editor;
    struct settings settings;

    ui::screen_host screens_ui{owner};
    ui::editor_host editors_ui{owner};
    ui::script_editor_host script_ui{owner};
    ui::script_work_host script_work_ui{owner};
    ui::lobby_host lobby_ui{owner};

    screen_router screens{owner};
    dialog_host dialogs{owner};
    package_flow packages{owner};
    menu_backdrop backdrop{owner};
    recording_flow recordings{owner};
    lobby_form lobby{owner};

    std::unique_ptr<editor::import_job> import_job;

    /// The preset modal's dry voice preview, owned here so closing the modal
    /// and destroying the game stop it through the same owner.
    std::unique_ptr<ui::voice_preview> preset_voice_preview;

    /// The script editor's background voice work and the inference session it
    /// reuses, owned here so leaving the editor releases the bridge instead of
    /// keeping it for the life of the process.
    std::shared_ptr<ui::script_voice::job_manager> script_voice_jobs;

    std::unique_ptr<engine::core::task_pool> tasks;
    std::unique_ptr<engine::core::task_pool> online_tasks;

    explicit game_core(game &owner_ref);
    void shutdown();
    void configure_runtime(const game::config &source);
    void setup_saved_state();
    void start_services(const game::config &source);
    void apply_window_mode();
    void update_play_audio(net::session &session_ref) const;
    void report_session_closed(const net::session &session_ref);
    void update_session();
    void handle_event(const SDL_Event &event) const;

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update(const engine::platform::frame &window);

    void draw(const engine::platform::frame &frame);
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_GAME_CORE_H
