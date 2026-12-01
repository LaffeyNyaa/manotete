#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/types.h"

#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/dialogue.h"
#include "mano/game/ui/map_links.h"
#include "mano/game/ui/online_api_dialog.h"

namespace mano::game::video {
class export_job;
}

namespace mano::game::core {
struct state;
}

namespace mano::game::ui {

namespace script_edit {
struct preview_voice_job;
}

/** The black mask a script preview fades through: it covers the editor, stays
    fully black while the previewed images reach VRAM, then reveals the whole
    stage at once, and closes the same way when the preview ends. */
enum class preview_black_phase { None, Cover, Hold, Reveal };

/** The black mask of a script preview and its progress. */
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
    bool line_valid = false;
    std::string background;
};

/** What requested the current asynchronous voice decode. */
enum class voice_preview_mode { None, Line, Audition };

/** Linear opacity approach used by view fades. */
struct fade {
    float current = 0.0f;
    float target = 0.0f;
    float speed = 6.0f;

    /** Whether the value already reached its target. */
    bool settled() const { return current == target; }

    /** Advances the value toward its target. */
    void advance(float delta) {
        const float step = speed * delta;

        if (std::fabs(target - current) <= step) {
            current = target;
        } else {
            current += target > current ? step : -step;
        }
    }
};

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

/** The join-game window, including its connecting state. */
struct join_state {
    int variant = 0;

    /** Fades the window across variant swaps, so the connecting and preview
        panels swap without popping; it runs out first when the shown variant
        no longer matches the session's. */
    struct fade fade{0.0f, 0.0f, 5.0f};

    /** Set so the address field takes focus only after the window settled. */
    bool focus_pending = true;
};

/** The new-game screen: host form and map picker. */
struct new_game_state {
    online_api_state online;

    /** The host form has been filled from the stored lobby options. */
    bool synced = false;

    /** The texts of the host form fields. */
    std::string room_text;

    std::string password_text;
    std::string capacity_text;
    std::string port_text;

    /** The map thumbnails of this visit have finished loading. */
    bool maps_ready = false;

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

    /** The drawn box of every item while a drag slides the others toward the
        slots it vacates; kept between frames so the movement stays smooth. */
    std::vector<engine::ui::rect> slots;
};

/** The character edit screen's own view data. */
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
    fade delete_modal{0.0f, 0.0f, 8.0f};
    fade package_message_modal{0.0f, 0.0f, 8.0f};

    /** Latched while the message dialog is shown, so its fade-out keeps the
        text it opened with; see `card_list_state`. */
    std::string package_message_text;

    float term_scroll = 0.0f;

    std::array<char, data::name_capacity> name{};
    std::array<char, 4> red{};
    std::array<char, 4> green{};
    std::array<char, 4> blue{};
    int gender_index = 1;
    int tts_index = 0;
    bool gender_open = false;
    bool tts_open = false;
};

/** The map edit screen's own view data. */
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
    std::string meta_signature;
    std::string floor_signature;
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

/** The scene edit screen's own view data. */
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
};

/** The video export settings dialog and the background job it starts. */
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

/** The script editor's chrome, selection, preview and voice generation. */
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
    std::string_view create_error;

    /** The script list's rename dialog and its edit buffer. */
    fade rename_modal{0.0f, 0.0f, 8.0f};

    std::size_t rename_index = 0;
    std::array<char, data::name_capacity> rename_name{};
    bool rename_focus = false;
    std::string_view rename_error;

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

    /** The video export dialog and the running background job. */
    video_export_session video_export;

    float preview_timer = 0.0f;

    /** The black mask that opens and closes the preview. */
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

    /** Which editor dropdown is open. */
    bool music_open = false;

    bool scene_open = false;
    bool speaker_open = false;
    std::array<std::array<bool, 3>, 4> actor_open{};

    /** The option panel box drawn last frame, so a press on an option does not
        reach the control behind it; cleared every frame by the panel pass. */
    engine::ui::rect dropdown_area{};

    /** The edited text of the selected line, kept while the keyboard types. */
    std::string line_text;

    /** The line start offsets of `line_text` and the text they were built from,
        kept so the text area does not rescan the dialogue every frame. */
    std::string line_starts_text;

    std::vector<std::size_t> line_starts;

    std::size_t text_scene = SIZE_MAX;
    std::size_t text_line = SIZE_MAX;

    /** The "saved" readout and the pending delete confirmation. */
    fade saved{0.0f, 0.0f, 6.0f};

    float saved_hold = 0.0f;
    int delete_target = 0;

    /** Playback bookkeeping of the preview stage. */
    std::size_t played_token = SIZE_MAX;

    std::string preview_music_path;
    bool chrome_was_visible = true;

    /** The pointer position that last changed the chrome visibility. */
    float chrome_mouse_x = 0.0f;

    float chrome_mouse_y = 0.0f;
};

/** One texture the play stage draws and the size it decoded to, so an image
    that did not change is not measured again. */
struct stage_image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    float width = 0.0f;
    float height = 0.0f;
};

/** One standing sprite frozen for the scene transition, with the position and
    opacity it had on the last frame before the switch. */
struct play_sprite_snapshot {
    std::string path;
    float x = 0.5f;
    float alpha = 1.0f;
};

/** The stage image and sprites of one frame, kept so a scene switch can fade
    the outgoing frame out instead of cutting to black. */
struct play_stage_snapshot {
    int scene = -1;
    std::string background;
    std::vector<play_sprite_snapshot> sprites;
};

enum class play_scene_fade { None, In, Out };

/** The black mask the play stage fades in and out around a scene switch; it
    only covers the background and sprites, never the interface. */
struct play_scene_transition {
    play_scene_fade phase = play_scene_fade::None;
    float alpha = 0.0f;
    play_stage_snapshot outgoing;
};

/** Seconds a play option menu fades in and out, matched to the scene switch
    mask so the options stay visible for the whole move transition. */
inline constexpr float menu_fade_seconds = 0.35f;

/** Derived from the duration so the fade speed cannot drift away from it. */
inline constexpr float menu_fade_speed = 1.0f / menu_fade_seconds;

/** One row of a play option menu, owning its label so the row stays valid
    after the scene or character data behind it changes mid-fade. */
struct menu_option_row {
    std::string label;
    engine::ui::widget_id id = 0;
    bool enabled = true;
    int kind = 0;
    std::uint32_t value = 0;
};

/** A top-screen notice; `y` survives between frames so the stack glides into
    its new places when an older notice leaves instead of snapping there. */
struct play_notice {
    std::string text;
    float alpha = 0.0f;
    float hold = 0.0f;
    float y = 0.0f;
    bool y_known = false;
    enum class phase { FadeIn, Hold, FadeOut, Done };
    phase current_phase = phase::FadeIn;
};

/** Which play panels and menus are open, and the view data they need. */
struct play_state {
    /** The two top preview buttons of the script editor. */
    bool history_open = false;

    bool characters_open = false;
    bool server_open = false;
    bool admin_open = false;
    bool admin_modal_open = false;
    bool kick_modal_open = false;
    bool move_menu_open = false;
    bool stand_menu_open = false;
    bool expression_menu_open = false;
    bool teleport_menu_open = false;

    /** The replay timeline strip dragged by the pointer. */
    bool timeline_dragging = false;

    bool timeline_was_paused = false;

    /** The background image of the stage and the path it was resolved from. */
    std::string background_src;

    stage_image background;

    /** Both standing expression images of each player, current first and
        previous second, by player id. */
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;

    /** The last live stage frame and the last scene it showed, so a scene
        switch can fade the outgoing frame before revealing the new one. */
    int stage_scene = -1;

    play_stage_snapshot stage_snapshot;
    play_scene_transition transition;

    /** The character card images of the character panel, by player id, with the
        size each decoded to. */
    std::unordered_map<std::uint32_t, stage_image> portraits;

    fade history{0.0f, 0.0f, 5.0f};
    fade characters{0.0f, 0.0f, 8.0f};
    fade server{0.0f, 0.0f, 8.0f};
    fade admin{0.0f, 0.0f, 8.0f};
    fade admin_login{0.0f, 0.0f, 8.0f};
    fade kick{0.0f, 0.0f, 8.0f};
    fade menus{0.0f, 0.0f, menu_fade_speed};

    /** The option menu kept on screen while its fade runs out, so closing a
        menu fades its buttons instead of dropping them at once. */
    int menus_kind = 0;

    /** Rows captured once on open and held until the fade ends, so a scene
        change cannot swap the options the player is still looking at. */
    std::vector<menu_option_row> menu_rows;

    fade voice_status{0.0f, 0.0f, 8.0f};
    fade moderation_notice{0.0f, 0.0f, 6.0f};
    std::string voice_status_text;
    std::string voice_status_next;
    bool voice_status_swapping = false;
    bool login_was_open = false;

    /** The typed chat line, the typed admin password and the notice text. */
    std::string chat;

    std::string admin_password;
    std::string moderation_notice_text;

    /** The dialog and menu labels, rebuilt into reused buffers every frame. */
    std::string expression_label;

    std::string send_label;
    std::string elided_label;

    /** The typewriter of the shown utterance and the utterance it belongs to,
        so a new line restarts the reveal even when its text repeats. */
    typewriter dialog_typer;

    std::uint32_t dialog_generation = 0;

    /** The generation of the newest net notice already consumed into
        `notices`, so a later pass over the event deque shows nothing twice. */
    std::uint64_t notice_cursor = 0;

    std::vector<play_notice> notices;

    /** The formatted ping readout of the server table and the kick dialog,
        reused so no row formats its own string every frame. */
    std::array<char, 32> ping_text{};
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

} // namespace mano::game::ui

#include "mano/game/ui/about.h"
