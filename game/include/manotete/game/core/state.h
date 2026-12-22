#ifndef MANOTETE_GAME_CORE_STATE_H
#define MANOTETE_GAME_CORE_STATE_H

#include <array>
#include <atomic>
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
#include "manotete/game/core/controller.h"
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
class server_browser;
struct session;
} // namespace manotete::game::net

namespace manotete::game::play {
struct driver;
class music_director;
class net_driver;
struct room;
} // namespace manotete::game::play

namespace manotete::game::recording {
class library;
class playback;
class recorder;
} // namespace manotete::game::recording

namespace manotete::game::ui {
class menu_background;
class voice_preview;
struct recording_manager_state;

namespace script_voice {
struct job_manager;
} // namespace script_voice
} // namespace manotete::game::ui

namespace manotete::game::core {
inline constexpr std::size_t message_capacity = 160;

/// The screen the game is showing.
enum class screen : std::uint8_t {
    Menu = 0,
    Settings,
    About,
    CharacterList,
    CharacterEdit,
    MapList,
    MapEdit,
    SceneEdit,
    ScriptList,
    ScriptEdit,
    NewGame,
    JoinGame,
    RoleSelect,
    Loading,
    PlayState,
    RecordingManager,
    Replay,
};

/// What kind of asset a picked file is imported as.
enum class dialog_kind : std::uint8_t {
    None = 0,
    CharacterSprite,
    CharacterVoice,
    CharacterPresetVoice,
    MapThumbnail,
    SceneImage,
    MapMusic,
    ScriptImport,
    ScriptExport,
    MapImport,
    MapExport,
    CharacterImport,
    CharacterExport,
    ScriptVoice,
    VideoExport,
    RecordingImport,
    RecordingExport,
};

/// What kind of card a pending deletion targets.
enum class delete_kind : std::uint8_t {
    None = 0,
    Character,
    Map,
    Expression,
    Scene,
};

/// Which package dialog currently blocks the screen.
enum class package_modal : std::uint8_t {
    None = 0,
    Message,
    Import,
    Overwrite,
};

/// How far a package import has progressed.
enum class package_stage : std::uint8_t { Probe = 0, Decision, Import, Done };

/// One map or character package import carried out off the main thread.
struct package_import_job {
    package_stage stage = package_stage::Probe;
    dialog_kind kind = dialog_kind::None;
    std::string path;
    std::string id;
    std::string name;
    bool probe_is_map = true;
    bool probe_ok = false;
    std::string probe_error;
    bool overwrite_approved = false;
    bool import_ok = false;
    std::string import_error;
    std::string imported_id;
    std::atomic<bool> finished = false;
};

/// One map or character package export carried out off the main thread.
struct package_export_job {
    dialog_kind kind = dialog_kind::None;
    std::string path;
    bool ok = false;
    std::string error;
    std::atomic<bool> finished = false;
};

/// One script package import or export carried out off the main thread.
/// The import writes files only; the changed screen adds the returned document
/// to the store, because a worker must never touch the store's script list the
/// main thread reads while drawing.
struct script_package_job {
    bool importing = true;
    bool ok = false;
    std::string error;
    std::string imported_id;

    /// The package file the worker reads or writes. The job holds it so the
    /// submitted task captures only pointers: copying a captured string would
    /// allocate inside the pool's non-throwing task wrapper.
    std::string path;

    data::script_document document;
    std::atomic<bool> finished = false;
};

/// The character being edited and the state of its modals.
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
};

/// The map being edited, its canvas view and the input state.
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

/// The script selected in the list and the message shown in the editor.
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

/// One character the host makes playable in its own room.
struct host_role {
    std::string character_id;
    bool unique = false;
};

/// The lobby form and the message shown beside it.
struct lobby_state {
    std::array<char, net::name_capacity> room_name{};
    int capacity = 0;
    std::array<char, net::password_capacity> admin_password{};
    int port = 0;
    std::size_t map_index = 0;
    bool map_selected = false;
    std::size_t character_index = 0;
    std::array<char, net::name_capacity> join_address{};
    std::array<char, message_capacity> message{};

    /// The room supplies its own role list instead of each player's.
    bool host_roles = false;

    /// The room hosts computer players driven by the configured online chat
    /// model; the setting travels with the room configuration.
    bool bots = false;

    bool role_list_open = false;

    std::vector<host_role> prepared_roles;

    /// The role list as it was when the modal opened, for a rollback.
    std::vector<host_role> prepared_snapshot;
};

/// Everything one running game instance owns.
struct state {
    /// Out of line, so a translation unit that owns a `state` needs no header
    /// of the pimpl types its unique pointers hold.
    state();

    ~state();
    state(const state &) = delete;
    state &operator=(const state &) = delete;
    state(state &&) = delete;
    state &operator=(state &&) = delete;

    engine::platform::app *app = nullptr;
    engine::gpu::renderer *gpu = nullptr;
    engine::ui::context *ui = nullptr;
    std::unique_ptr<ui::settings_state> settings_view;
    std::unique_ptr<ui::join_state> join_view;
    std::unique_ptr<ui::new_game_state> new_view;
    std::unique_ptr<ui::role_select_state> role_view;
    std::unique_ptr<ui::card_list_state> editor_view;
    std::unique_ptr<ui::character_state> character_view;
    std::unique_ptr<ui::map_state> map_view;
    std::unique_ptr<ui::scene_state> scene_view;
    std::unique_ptr<ui::script_state> script_view;
    std::unique_ptr<ui::play_state> play_view;
    std::unique_ptr<ui::overlay_state> overlays;

    /// The room the play screen draws and the actions it sends, pointing at
    /// the live session or the recording playback; refreshed every frame.
    play::room *active_room = nullptr;

    play::driver *active_driver = nullptr;

    /// The one music owner of this game instance; every screen that starts or
    /// stops audio goes through it so an owner change never cuts a track.
    std::unique_ptr<play::music_director> music;

    double play_position = 0.0;
    double play_duration = 0.0;
    std::unique_ptr<manotete::game::assets::cache> assets;
    engine::media::audio *audio = nullptr;
    std::unique_ptr<manotete::game::data::store> data;
    std::unique_ptr<manotete::game::net::session> session;

    /// Probes the saved servers for the join screen; idle outside that screen.
    std::unique_ptr<manotete::game::net::server_browser> server_browser;

    /// The live session wrapped as the play driver, so no screen builds a
    /// network message; rebuilt whenever the room is replaced.
    std::unique_ptr<play::net_driver> session_driver;

    std::size_t delete_index = 0;
    std::uint64_t fps_window_start_ns = 0;
    std::uint64_t last_frame_ns = 0;
    SDL_Mutex *dialog_mutex = nullptr;
    std::unique_ptr<engine::core::task_pool> tasks;
    std::unique_ptr<engine::core::task_pool> online_tasks;
    std::unique_ptr<manotete::game::editor::import_job> import_job;

    /// The preset modal's dry voice preview, owned here so closing the modal
    /// and destroying the state stop it through the same owner.
    std::unique_ptr<ui::voice_preview> preset_voice_preview;

    std::unique_ptr<package_import_job> package_job;
    std::unique_ptr<package_export_job> package_export;
    std::unique_ptr<script_package_job> script_package;
    std::size_t package_revision = 0;

    /// The recording chosen for an export, captured when its save dialog
    /// opens, because the dialog result arrives later.
    std::size_t recording_export_index = 0;

    /// Recording, playback and menu background state. These are declared after
    /// the worker pools they use, so their destructors still see a live pool.
    std::unique_ptr<ui::menu_background> menu_background;

    std::unique_ptr<ui::menu_background> menu_background_next;
    std::unique_ptr<ui::recording_manager_state> recording_view;
    std::unique_ptr<recording::library> recordings;
    std::unique_ptr<recording::recorder> recorder;
    std::unique_ptr<recording::playback> playback;
    SDL_DialogFileFilter dialog_filter{};

    /// The script editor's background voice work and the inference session it
    /// reuses, owned here so leaving the editor releases the bridge instead of
    /// keeping it for the life of the process.
    std::shared_ptr<ui::script_voice::job_manager> script_voice_jobs;

    /// Cache keys the transition keeps black for until they are in VRAM, so a
    /// screen never fades in over images that are still decoding.
    std::vector<std::string> transition_assets;

    /// Directories still to be played, drawn at random without repeats; the
    /// bag is refilled once it runs out so a short library never replays the
    /// same recording twice in a row.
    std::vector<std::string> menu_background_queue;

    std::vector<std::string> menu_background_failed;
    std::string settings_path;
    std::string version;
    std::string dialog_path;
    std::string dialog_filter_name;
    std::string dialog_filter_pattern;
    std::string package_message;
    std::string package_overwrite_text;
    std::string menu_background_directory;

    /// The editable text of fixed-length field buffers, keyed by widget id and
    /// held between frames so drawing a field never rebuilds its string; the
    /// buffers stay authoritative, so a value arriving from the network reaches
    /// the field on the next frame it draws. Each game instance owns its own,
    /// so no test's fields leak into another.
    std::unordered_map<engine::ui::widget_id, std::string> field_texts;

    /// The About page keeps its view state by value, so entering it needs no
    /// per-screen allocation.
    ui::about_state about;

    script_editor_state script_editor;
    map_editor_state map_editor;
    lobby_state lobby;
    struct settings settings;
    character_editor_state character_editor;
    engine::gpu::texture_id github_icon = engine::gpu::texture_none;
    float return_menu_confirm_alpha = 0.0F;
    screen current_screen = screen::Menu;
    screen pending_screen = screen::Menu;
    float transition_alpha = 0.0F;
    delete_kind delete_type = delete_kind::None;
    float fps = 0.0F;
    std::uint32_t fps_frame_count = 0;
    dialog_kind dialog_type = dialog_kind::None;
    float import_phase = 0.0F;
    package_modal package_modal_active = package_modal::None;

    /// The controller applies this cover to every screen, so a menu-only
    /// loading state must not darken a normal screen.
    float menu_cover = 0.0F;

    /// The replay timeline readout the play screen draws, refreshed from the
    /// playback engine every frame.
    bool play_loading = false;

    bool play_failed = false;
    bool play_paused = false;
    bool play_seeking = false;
    bool return_menu_confirm_open = false;
    bool language_changed = false;
    bool translation_available = false;
    bool transition_pending = false;

    /// Set when the transition has just revealed the recording manager: that
    /// screen also stays black while the library finishes the deletions it
    /// queued earlier, so a recording about to be pruned never shows up.
    bool transition_library_hold = false;

    /// Set when a teardown must release the whole texture cache, and cleared
    /// by the controller once the screen is fully covered: dropping textures
    /// while the outgoing screen still draws them paints the fallback colour
    /// over the frame, which reads as a white flash instead of a fade.
    bool assets_release_pending = false;

    bool fullscreen = false;
    bool delete_confirm_open = false;

    /// The shared error dialog; file and export failures both show through it
    /// so the player never gets several overlapping popups.
    bool error_open = false;

    bool package_busy = false;
    bool package_export_busy = false;
    bool menu_background_started = false;

    /// Set when the menu was entered while the session recording was still
    /// finalizing: the short-recording sweep and the rescan wait for it, so a
    /// recording that is about to be deleted is never listed or played.
    bool menu_cleanup_pending = false;

    std::array<char, net::name_capacity> nickname_buffer{};
};

void set_screen(state &game, screen target);
void save_settings(state &game);

/// Opens the store and loads the saved options, applying the saved language
/// and following character folders the load renamed; true when a saved lobby
/// choice followed a renamed folder, so the caller must save settings again.
bool load_settings_and_store(state &game);

/// Copies the saved lobby roles whose character still exists into `roles`, in
/// saved order, so the room form never offers a role for a deleted character.
void assign_lobby_roles(const std::vector<lobby_role> &saved,
                        const std::vector<data::character> &characters,
                        std::vector<host_role> &roles);

/// Redirects the saved lobby character and prepared roles to a character whose
/// folder id changed; true when anything referenced the old id.
bool remap_lobby_character(state &game, std::string_view old_id,
                           std::string_view new_id);

void apply_title(state &game);
void apply_display_mode(state &game, int display_mode);
std::string absolute_path(state &game, const std::string &relative);

void open_dialog(state &game, dialog_kind kind, std::string_view filter_key,
                 std::string_view pattern);

void open_save_dialog(state &game, dialog_kind kind,
                      std::string_view filter_key, std::string_view pattern,
                      const std::string &suggested_name = {});

/// Builds a safe package file name from an entity name and id.
std::string package_export_filename(const std::string &name,
                                    const std::string &id,
                                    std::string_view extension);

/// Closes the active package dialog and cancels a pending import when needed.
void close_package_modal(state &game);

/// Approves an overwrite and submits the pending package import.
void confirm_package_overwrite(state &game);

/// Starts a map or character package import from a chosen path.
void start_package_import(state &game, const std::string &path,
                          dialog_kind kind);

/// Collects a finished package probe or import on the main thread.
void poll_package_import(state &game);

/// Collects a finished package export on the main thread.
void poll_package_export(state &game);

/// Writes a map or character package to the chosen path.
void export_package(state &game, const std::string &path, dialog_kind kind);

/// Starts a script package import or export on the worker pool, so a big
/// package never freezes the frame it was picked from.
void import_script_package(state &game, const std::string &path);

void export_script_package(state &game, const std::string &path);

/// Collects a finished script package job and shows its result.
void poll_script_package(state &game);

/// The room the play screen draws: the live session or the recording
/// playback, whichever is running.
play::room *active_play_room(state &game);

/// The actions the play screen sends to the live session or the recording
/// playback.
play::driver *active_play_driver(state &game);

/// True on the play screen and on the replay screen.
bool play_screen_active(const state &game);

/// Starts playing one recording on the replay screen.
void start_recording_playback(state &game, const std::string &directory);

/// Jumps the replay timeline; the playback prepares the new state on a worker
/// and pauses while the user drags.
void request_replay_seek(state &game, double seconds);

void request_replay_pause_toggle(state &game);

/// Leaves the replay screen, releasing its playback and room resources.
void stop_recording_playback(state &game);

/// Starts the random recording that fills the main menu background, if any
/// recording is playable, and queues the short-recording cleanup. While the
/// session recording is still finalizing, the cleanup and the listing both wait
/// for it and the menu stays covered until they settle. Runs its listing and
/// loading on worker threads; returning from a normal screen keeps the
/// recording already playing.
void refresh_menu_background(state &game);

/// Advances the menu backdrop on every screen: audio, playback and scene
/// switches keep running until a play screen stops it. The black cover is
/// driven only while the menu is visible.
void update_menu_background(state &game);

/// Releases the menu backdrop and its audio when loading or a playable room
/// takes over.
void stop_menu_background(state &game);

/// Draws the main menu background behind the menu controls.
void draw_menu_background(state &game);

/// Starts recording the session the game plays, once it entered the room.
void begin_session_recording(state &game);

/// Explicitly saves the current recording when the game is left.
void end_session_recording(state &game);

/// Advances recording, playback and menu background work.
void update_recording_flow(state &game);
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_STATE_H
