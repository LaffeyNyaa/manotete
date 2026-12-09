#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::video {
class export_job;
}

namespace manotete::engine::core {
class background_task_set;
}

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {

namespace script_edit {
struct preview_voice_job;
}

/** The black mask a script preview fades through: it covers the editor, stays
    fully black while the previewed images reach VRAM, then reveals the whole
    stage at once, and closes the same way when the preview ends. */
enum class preview_black_phase { None, Cover, Hold, Reveal };

/** How much background text a map holds, sized for a few paragraphs of bot
    context rather than a document; the editor's buffer commits into the map
    at most this much minus one for the terminator. */
inline constexpr std::size_t map_background_capacity = 4096;

struct preview_black {
    preview_black_phase phase = preview_black_phase::None;
    float alpha = 0.0f;

    /** Seconds spent fully black; the mask never reveals earlier, so both ends
        of a preview hold black for at least a second. */
    float held = 0.0f;

    /** Set once the preview is leaving, so the mask closes and reveals the
        editor again before the preview resets itself. */
    bool closing = false;

    /** Whether the mask still covers the screen, which also blocks input. */
    bool blocking() const { return phase != preview_black_phase::None; }
};

/** A stage-only black fade shown while the editor switches scenes. */
enum class stage_fade_phase { None, In, Out };

/** The outgoing scene kept visible while a stage fade reaches black. */
struct stage_fade {
    stage_fade_phase phase = stage_fade_phase::None;
    float alpha = 0.0f;

    /** Frames elapsed in the current direction of the export render, so the
        offscreen preview fades on the same frame counts as the timeline. */
    int frames = 0;

    std::size_t scene = SIZE_MAX;
    std::size_t line = SIZE_MAX;
    std::string background;
};

/** What requested the current asynchronous voice decode. */
enum class voice_preview_mode { None, Line, Audition };

/** The About page's view state; its fields are defined in `ui/about.h`. */
struct about_state;

/** Per-screen state that lives only while its screen is shown. */
struct settings_state {
    int tab = 0;
    int pending_tab = -1;
    float tab_fade = 1.0f;
    bool language_open = false;
    bool display_open = false;
};

struct join_state {
    int variant = 0;

    /** Fades the window across variant swaps, so the connecting and preview
        panels swap without popping; it runs out first when the shown variant
        no longer matches the session's. */
    struct fade fade{0.0f, 0.0f, 5.0f};

    /** The saved server the list has selected, by settings index. */
    std::size_t selected = 0;

    /** The saved servers were probed since the list was shown, so reopening the
        screen starts a fresh round instead of showing stale results. */
    bool refreshed = false;

    /** The preview cancel or failure back button starts leaving; the session is
        released and the list fades back once the view reaches zero. */
    bool leave_pending = false;

    /** Seconds left in the double-click window of a server row, and the row it
        belongs to. */
    float click_timer = 0.0f;

    std::size_t click_index = static_cast<std::size_t>(-1);

    /** The add-server dialog: address field, validation line and focus flag. */
    struct fade add_modal{0.0f, 0.0f, 8.0f};
    std::string add_address;
    std::string add_error;
    bool add_focus = false;

    /** The delete confirmation dialog; its text is latched when opened so it
        keeps the same row through the fade out. */
    struct fade delete_modal{0.0f, 0.0f, 8.0f};
    std::size_t delete_index = 0;
    std::string delete_text;
};

struct new_game_state {
    online_api_state online;

    /** The host form has been filled from the stored lobby options. */
    bool synced = false;

    std::string room_text;

    std::string password_text;
    std::string capacity_text;
    std::string port_text;

    /** The map thumbnails of this visit have finished loading. */
    bool maps_ready = false;

    /** Fades the map cards in once their thumbnails are in VRAM. */
    fade maps_fade{0.0f, 0.0f, 7.0f};

    bool role_add_open = false;
    int role_add_index = 0;
    bool role_add_dropdown_open = false;

    /** The role list and its add dialog fade in and out as a whole, so the
        window stays drawn with its controls fading until the fade reaches
        zero instead of popping away. */
    fade role_list_modal{0.0f, 0.0f, 8.0f};

    fade role_add_modal{0.0f, 0.0f, 8.0f};

    /** A cancelled role list rolls its edits back only after the fade, so the
        rows do not change visibly while the window fades out. */
    bool role_list_cancelled = false;

    bool floor_open = false;
};

/** The role picker shown after a player has reached a room. */
struct role_select_state {
    float scroll = 0.0f;
};

/** Shared by the character and map card lists. */
struct card_list_state {
    /** The card images of this visit have finished loading. */
    bool assets_ready = false;

    /** The texture paths this list waits on, kept while it loads so a large
        list does not resolve every card's path again on every frame; cleared
        when the list is left and rebuilt when a package import changes it. */
    std::vector<std::string> asset_paths;

    std::size_t asset_paths_revision = 0;

    fade assets_fade{0.0f, 0.0f, 3.0f};

    fade delete_modal{0.0f, 0.0f, 8.0f};
    fade import_modal{0.0f, 0.0f, 8.0f};
    fade overwrite_modal{0.0f, 0.0f, 8.0f};
    fade message_modal{0.0f, 0.0f, 8.0f};
    std::size_t package_revision_seen = 0;
    float scroll = 0.0f;

    /** The texts latched when their dialog opened, so a panel that is still
        fading out keeps the message it was opened with instead of reading the
        shared text another result may already have replaced. */
    std::string import_text;

    std::string overwrite_text;
    std::string message_text;
};

/** A list whose rows travel with its data while the mouse drags one. */
struct reorder_list_view {
    bool dragging = false;
    bool moved = false;
    std::size_t dragged = 0;
    std::size_t drop = 0;
    float press_x = 0.0f;
    float press_y = 0.0f;

    /** True while the running drag was started by a touch long press, so it
        ends on finger release and never reports the original click. */
    bool touch_drag = false;

    /** The drawn box of every item while a drag slides the others toward the
        slots it vacates; kept between frames so the movement stays smooth. */
    std::vector<engine::ui::rect> slots;
};

struct character_state {
    std::size_t synced_character = SIZE_MAX;

    /** The character the view buffers were filled from. */
    std::string synced_id;

    /** The expression images of this visit have finished loading. */
    bool expressions_ready = false;

    /** Reveals the expression grid once its images finish loading. */
    fade expressions_fade{0.0f, 0.0f, 7.0f};

    reorder_list_view expressions;
    fade expression_modal{0.0f, 0.0f, 8.0f};
    fade terms_modal{0.0f, 0.0f, 8.0f};
    fade presets_modal{0.0f, 0.0f, 8.0f};
    fade delete_modal{0.0f, 0.0f, 8.0f};
    fade package_message_modal{0.0f, 0.0f, 8.0f};

    /** Latched while the message dialog is shown, so its fade-out keeps the
        text it opened with; see `card_list_state`. */
    std::string package_message_text;

    /** The preset the modal detail pane edits. */
    std::size_t preset_index = 0;

    std::array<char, data::name_capacity> name{};
    std::array<char, 4> red{};
    std::array<char, 4> green{};
    std::array<char, 4> blue{};
    int gender_index = 1;
    int tts_index = 0;
    bool gender_open = false;
    bool tts_open = false;
};

struct map_state {
    std::size_t synced_map = SIZE_MAX;

    /** The map thumbnail and every scene image have finished loading. */
    bool canvas_ready = false;

    fade canvas_fade{0.0f, 0.0f, 3.0f};

    std::vector<bool> ghosts;
    std::vector<link_card> places;

    /** One faded scene card and one faded link of the canvas. */
    struct card_fade {
        link_card place;
        fade value{0.0f, 0.0f, 5.0f};
    };

    struct link_fade {
        link_segment shape;
        fade value{0.0f, 0.0f, 5.0f};
    };

    std::array<char, data::name_capacity> name{};

    /** The edited background text and the stored text the buffer was last
        filled from; the buffer commits into the map on focus loss like the
        name field, so typing does not rewrite the map's JSON every frame. */
    std::array<char, map_background_capacity> background{};

    std::string background_sync;

    /** Set while the background area holds an uncommitted edit, so focus loss
        writes the map back only after a real change: a stored text longer
        than the buffer shows truncated and must not be shortened by merely
        visiting it. */
    bool background_edited = false;

    /** The edited map's metadata and storeys as last seen, folded to hashes so
        the canvas re-measures only when the map changed; `floors` keeps the
        sorted storeys the dropdown and canvas draw. */
    std::uint64_t meta_hash = 0;

    std::uint64_t floor_hash = 0;
    bool meta_ready = false;
    bool floor_hash_valid = false;
    std::vector<float> floors;

    bool spawn_open = false;
    bool floor_open = false;
    std::vector<card_fade> cards;
    std::vector<link_fade> lines;
    fade context_menu{0.0f, 0.0f, 8.0f};
    fade delete_modal{0.0f, 0.0f, 8.0f};
    fade music_modal{0.0f, 0.0f, 8.0f};
    fade package_message_modal{0.0f, 0.0f, 8.0f};

    /** Latched while the message dialog is shown, so its fade-out keeps the
        text it opened with; see `card_list_state`. */
    std::string package_message_text;
};

struct scene_state {
    std::size_t synced_scene = SIZE_MAX;
    reorder_list_view adjacent;

    /** The scene image of this visit has finished loading. */
    bool preview_ready = false;

    fade preview_fade{0.0f, 0.0f, 5.0f};

    fade adjacent_modal{0.0f, 0.0f, 8.0f};

    std::array<char, data::name_capacity> name{};
    std::array<char, 32> x{};
    std::array<char, 32> y{};
    std::array<char, 32> z{};
    std::array<char, 32> yaw{};
    bool music_open = false;
    bool adjacent_open = false;

    /** The music dropdown labels, kept between frames while the panel is open;
        `music_labels_key` folds the track list and the language they were
        built for, so a changed map or locale rebuilds them. */
    std::shared_ptr<const std::vector<std::string>> music_labels;

    std::uint64_t music_labels_key = 0;
};

/** One sprite of the script editor's stage; it mirrors the played stage's
    sprite animation so adding, hiding or moving a character and switching its
    expression ease instead of snapping. */
struct script_stage_actor {
    std::string character_id;

    /** Position among the line's actors, so two entries of the same character
        animate as separate sprites. */
    std::size_t slot = 0;

    engine::gpu::texture_id texture = engine::gpu::texture_none;
    engine::gpu::texture_id previous_texture = engine::gpu::texture_none;
    bool previous_valid = false;

    /** Whether the previous texture is an expression of the same character,
        which is held fully opaque under the incoming image instead of fading
        out with it. */
    bool previous_same_character = false;

    float expression_fade = 1.0f;
    float alpha = 0.0f;
    float target_alpha = 0.0f;
    float x = 0.5f;
    float x_velocity = 0.0f;
    float target_x = 0.5f;
    int width = 0;
    int height = 0;
    int previous_width = 0;
    int previous_height = 0;

    /** Whether the sprite is drawn as a humanoid standing full height rather
        than a whole picture; the previous image keeps the flag it faded in
        with, so a flag change cross-fades without a size jump. */
    bool humanoid = true;

    bool previous_humanoid = true;
};

struct video_export_session {
    bool settings_open = false;

    bool resolution_open = false;

    bool frame_rate_open = false;
    int resolution = 2;
    int frame_rate = 1;
    std::string path;
    std::shared_ptr<video::export_job> job;

    /** Set when the exit button asked the running job to stop, so the progress
        dialog keeps a localized cancelling title until the job settles. */
    bool cancelling = false;

    /** Set for one app frame when a pointer or key event arrived, so the
        offscreen renderer does not consume that input in `begin_frame`. */
    bool input_seen = false;

    /** Settings dialog and progress overlay opacity: both fade in when they
        appear and fade out before they close, so neither pops. */
    fade settings{0.0f, 0.0f, 8.0f};

    fade progress{0.0f, 0.0f, 8.0f};

    /** The title the progress dialog shows, held from its last running phase
        so the closing fade keeps its wording instead of following the phase a
        finished job reports. */
    std::string progress_title;

    /** Highest fraction the progress bar has shown, so a cancel or failure
        holds it where the job stopped while the dialog fades out instead of
        snapping back to zero. */
    float shown = 0.0f;

    /** Set while the chosen path already exists and the export waits for the
        overwrite confirmation, so the prompt survives frames and fades with
        the settings dialog. */
    bool overwrite_pending = false;

    fade overwrite{0.0f, 0.0f, 8.0f};
};

struct script_state {
    std::size_t synced_script = SIZE_MAX;
    std::size_t scene_index = 0;
    std::size_t line_index = 0;

    /** Chrome opacity target: 1 over UI, 0 over the central stage. */
    bool chrome_visible = true;

    fade chrome{1.0f, 1.0f, 8.0f};
    fade message_modal{0.0f, 0.0f, 8.0f};
    fade delete_modal{0.0f, 0.0f, 8.0f};

    /** The script list's creation dialog, map binding and edit buffer. */
    fade create_modal{0.0f, 0.0f, 8.0f};

    std::array<char, data::name_capacity> create_name{};
    int create_map_index = 0;
    bool create_map_open = false;
    bool create_focus = false;
    std::string create_error;

    /** The script list's rename dialog and its edit buffer. */
    fade rename_modal{0.0f, 0.0f, 8.0f};

    std::size_t rename_index = 0;
    std::array<char, data::name_capacity> rename_name{};
    bool rename_focus = false;
    std::string rename_error;

    bool preview_active = false;
    bool preview_scene_only = false;
    std::size_t preview_line = 0;

    /** The exclusive end of the flat preview range; a scene preview stops at
        the end of that scene instead of the end of the script. */
    std::size_t preview_end = 0;

    /** Set on the offscreen preview the exporter drives: live audio stays
        silent and every line runs for its prepared timeline duration. */
    bool export_mode = false;

    const std::vector<double> *export_voice_durations = nullptr;

    /** Frame rate of the offscreen render, so export pacing counts frames
        instead of accumulating a float delta that drifts off the timeline. */
    int export_frame_rate = 30;

    int preview_typer_frames = 0;
    int preview_voice_frames = 0;
    int preview_delay_frames = 0;

    video_export_session video_export;

    float preview_timer = 0.0f;

    preview_black black;

    /** The cache keys the mask keeps black until they settled, so a preview
        never reveals a stage whose images are still decoding. */
    std::vector<std::string> preview_assets;

    /** The typewriter of the previewed line and the line it belongs to, so a
        new line restarts the reveal. */
    typewriter preview_typer;

    std::size_t preview_typer_line = SIZE_MAX;

    /** The line and background currently committed to the stage, so a scene
        change can keep drawing the outgoing stage until it is black. */
    std::size_t preview_shown_scene = SIZE_MAX;

    std::size_t preview_shown_line = SIZE_MAX;
    bool preview_shown_valid = false;

    struct stage_fade stage_fade;

    std::size_t stage_scene = SIZE_MAX;
    std::size_t stage_line = SIZE_MAX;
    std::string stage_background;
    bool stage_initialized = false;

    /** The line whose dialogue scroll offset is held, so a new line starts at
        the top while editing a long line keeps its position. */
    std::size_t dialogue_scroll_scene = SIZE_MAX;

    std::size_t dialogue_scroll_line = SIZE_MAX;

    /** Background decoding of the current preview or audition voice. */
    std::shared_ptr<script_edit::preview_voice_job> voice_job;

    /** The threads behind `voice_job`; the editor holds them, so closing it
        joins a decode that still runs instead of leaving it detached. Created
        on the first preview and shared by copies of this state. */
    std::shared_ptr<engine::core::background_task_set> voice_decoders;

    /** The script scene the preview voice is treated as spoken in, so its
        reverberation matches the played stage. */
    int voice_source_scene = -1;

    std::uint64_t voice_token = 0;
    voice_preview_mode voice_mode = voice_preview_mode::None;
    bool voice_pending = false;
    bool voice_finished = false;
    float voice_remaining = 0.0f;

    std::string background_src;
    engine::gpu::texture_id background_texture = engine::gpu::texture_none;
    int background_width = 0;
    int background_height = 0;

    /** The stage sprites of the shown line, animated like the played stage. */
    std::vector<script_stage_actor> stage_actors;

    /** The decoded size of each preview sprite texture, so a sprite that did
        not change is not measured again. */
    std::unordered_map<engine::gpu::texture_id, std::pair<int, int>>
        preview_sprite_sizes;

    std::string message;

    /** The online API dialogs opened from the voice panel. */
    online_api_state online_api;

    bool voice_busy = false;
    std::size_t voice_total = 0;
    std::size_t voice_done = 0;
    std::string voice_status;

    bool music_open = false;

    /** The voice panel's tone dropdown, hidden when the backend has no tone. */
    bool tone_open = false;

    /** The script editor's dropdown labels, shared with their option panels
        while open; each key folds the data and language they were built from,
        so an edit elsewhere rebuilds only the affected list. */
    std::shared_ptr<const std::vector<std::string>> music_options;

    std::shared_ptr<const std::vector<std::string>> scene_options;
    std::shared_ptr<const std::vector<std::string>> speaker_options;
    std::shared_ptr<const std::vector<std::string>> tone_options;
    std::uint64_t music_options_key = 0;
    std::uint64_t scene_options_key = 0;
    std::uint64_t speaker_options_key = 0;
    std::uint64_t tone_options_key = 0;

    bool scene_open = false;
    bool speaker_open = false;
    std::array<std::array<bool, 3>, 4> actor_open{};

    /** The option panel box drawn last frame, so a press on an option does not
        reach the control behind it; cleared every frame by the panel pass. */
    engine::ui::rect dropdown_area{};

    /** The edited text of the selected line, kept while the keyboard types. */
    std::string line_text;

    std::size_t text_scene = SIZE_MAX;
    std::size_t text_line = SIZE_MAX;

    /** The "saved" readout and the pending delete confirmation. */
    fade saved{0.0f, 0.0f, 6.0f};

    float saved_hold = 0.0f;
    int delete_target = 0;

    std::size_t played_token = SIZE_MAX;

    std::string preview_music_path;
    bool chrome_was_visible = true;

    /** The pointer position that last changed the chrome visibility. */
    float chrome_mouse_x = 0.0f;

    float chrome_mouse_y = 0.0f;
};

/** One error waiting behind the visible dialog, shown once the previous one
    has finished fading out. */
struct queued_error {
    std::string title;
    std::string message;
};

/** How many errors may wait behind the visible dialog. The newest beyond it is
    dropped, because the failure that arrived first is the one the player still
    has to read. */
inline constexpr std::size_t error_queue_capacity = 8;

/** What showing one more error does to the shared dialog. */
enum class error_admission { Show, Queue, Drop };

/** Decides where a new error goes: the dialog on screen keeps its text until it
    is dismissed, an error arriving while it fades out waits in the queue, and
    anything beyond the capacity is dropped. */
inline error_admission admit_error(bool visible, bool fading,
                                   std::size_t queued) {
    if (visible) {
        return error_admission::Drop;
    }

    if (!fading) {
        return error_admission::Show;
    }

    return queued < error_queue_capacity ? error_admission::Queue
                                         : error_admission::Drop;
}

/** Whether the error dialog shows nothing and its fade fully closed, so its
    snapshot can be released and the next queued error may take over. */
inline bool error_dialog_idle(bool open, const fade &error) {
    return !open && error.target <= 0.0f && error.current <= 0.0f;
}

/** Whether a closed dialog has fully faded out, so its snapshot text may be
    released without shrinking a panel that is still visible. */
inline bool dialog_released(const fade &value) {
    return value.target <= 0.0f && value.current <= 0.0f;
}

/** Captures the kind the busy dialog reports on the frame it opens: the panel
    outlives its job while it fades out, and by then a job of the other kind may
    already be running behind it. */
inline void latch_busy_kind(bool busy, bool exporting, bool &latched,
                            bool &latched_exporting) {
    if (!busy) {
        latched = false;
        return;
    }

    if (latched) {
        return;
    }

    latched = true;
    latched_exporting = exporting;
}

/** The fps hud and the import dialogs drawn over every screen. */
struct overlay_state {
    fade busy{0.0f, 0.0f, 9.0f};
    fade error{0.0f, 0.0f, 9.0f};
    fade hud_fade{0.0f, 0.0f, 8.0f};

    /** The job kind the busy panel is showing, frozen when it opened. */
    bool busy_open = false;

    bool busy_exporting = false;

    /** The texts the error dialog draws, frozen when it opened, so an error
        arriving during the fade-out cannot rewrite a message still on
        screen. */
    std::string error_title;

    std::string error_message;

    /** Errors that arrived while the previous one was still fading out. */
    std::vector<queued_error> error_queue;
};

/** Clears the transient dialogs the screen a transition just left owned: its
    confirmations and finished package messages must not leak into the next
    screen. Running import, export and video jobs, and the shared error dialog,
    belong to the game rather than to a screen, so they survive. */
void clear_departed_screen_dialogs(core::state &game);

} // namespace manotete::game::ui

#include "manotete/game/ui/about.h"
