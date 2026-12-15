#ifndef MANOTETE_GAME_UI_STATE_SCRIPT_H
#define MANOTETE_GAME_UI_STATE_SCRIPT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/online_api_dialog.h"

namespace manotete::game::video {
class export_job;
}

namespace manotete::engine::core {
class background_task_set;
}

namespace manotete::game::ui {
namespace script_edit {
struct preview_voice_job;
}

/** The black mask a script preview fades through: it covers the editor, stays
    fully black while the previewed images reach VRAM, then reveals the whole
    stage at once, and closes the same way when the preview ends. */
enum class preview_black_phase : std::uint8_t { None, Cover, Hold, Reveal };

struct preview_black {
    preview_black_phase phase = preview_black_phase::None;
    float alpha = 0.0F;

    /** Seconds spent fully black; the mask never reveals earlier, so both ends
        of a preview hold black for at least a second. */
    float held = 0.0F;

    /** Set once the preview is leaving, so the mask closes and reveals the
        editor again before the preview resets itself. */
    bool closing = false;

    /** Whether the mask still covers the screen, which also blocks input. */
    [[nodiscard]] bool blocking() const {
        return phase != preview_black_phase::None;
    }
};

/** A stage-only black fade shown while the editor switches scenes. */
enum class stage_fade_phase : std::uint8_t { None, In, Out };

/** The outgoing scene kept visible while a stage fade reaches black. */
struct stage_fade {
    stage_fade_phase phase = stage_fade_phase::None;
    float alpha = 0.0F;

    /** Frames elapsed in the current direction of the export render, so the
        offscreen preview fades on the same frame counts as the timeline. */
    int frames = 0;

    std::size_t scene = SIZE_MAX;
    std::size_t line = SIZE_MAX;
    std::string background;
};

/** What requested the current asynchronous voice decode. */
enum class voice_preview_mode : std::uint8_t { None, Line, Audition };

/** One sprite of the script editor's stage; it mirrors the played stage's
    sprite animation so adding, hiding or moving a character and switching its
    expression ease instead of snapping. */
struct script_stage_actor {
    std::string character_id;

    /** Position among the line's actors, so two entries of the same character
        animate as separate sprites. */
    std::size_t slot = 0;

    engine::gpu::texture_id texture = engine::gpu::texture_none;

    /** The texture a changed expression dissolves out of; empty once the fade
        finished, because the handle itself keeps the last value it held. */
    std::optional<engine::gpu::texture_id> previous_texture;

    /** Whether the previous texture is an expression of the same character,
        which is held fully opaque under the incoming image instead of fading
        out with it. */
    bool previous_same_character = false;

    float expression_fade = 1.0F;
    float alpha = 0.0F;
    float target_alpha = 0.0F;
    float x = 0.5F;
    float x_velocity = 0.0F;
    float target_x = 0.5F;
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
    fade settings{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    fade progress{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /** The title the progress dialog shows, held from its last running phase
        so the closing fade keeps its wording instead of following the phase a
        finished job reports. */
    std::string progress_title;

    /** Highest fraction the progress bar has shown, so a cancel or failure
        holds it where the job stopped while the dialog fades out instead of
        snapping back to zero. */
    float shown = 0.0F;

    /** Set while the chosen path already exists and the export waits for the
        overwrite confirmation, so the prompt survives frames and fades with
        the settings dialog. */
    bool overwrite_pending = false;

    fade overwrite{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
};

/** The speaker cards' dropdown labels, rebuilt only when their source changed:
    every open card redraws its list each frame, and rebuilding one means
    walking every character or position and copying each name, so each list
    remembers the key it was built from; the containers belong to the script
    state rather than to a static because every test and editor instance shares
    one process. */
struct script_actor_options {
    std::uint64_t characters_key = 0;
    std::uint64_t positions_key = 0;
    std::vector<std::string> characters;
    std::vector<std::string> positions;

    /** The expression label lists by cache key, and the slot the next one
        replaces; the cap keeps a handful of characters' expressions alive
        instead of growing without bound. */
    std::vector<std::pair<std::uint64_t, std::vector<std::string>>> expressions;

    std::size_t expression_turn = 0;

    /** The list an actor without a character shows; never allocates. */
    std::vector<std::string> no_expressions;
};

struct script_state {
    /** The script this view last synced with. Flows that act on a script from
        outside the editor follow the visible one instead of an index that moved
        underneath them; empty before the editor has drawn once. */
    std::optional<std::size_t> synced_script;

    std::size_t scene_index = 0;
    std::size_t line_index = 0;
    std::size_t rename_index = 0;
    std::size_t preview_line = 0;

    /** The exclusive end of the flat preview range; a scene preview stops at
        the end of that scene instead of the end of the script. */
    std::size_t preview_end = 0;

    const std::vector<double> *export_voice_durations = nullptr;

    /** The line the preview typewriter last started; empty once the preview is
        reset, so the same line types in again after a stop. */
    std::optional<std::size_t> preview_typer_line;

    /** The line and background currently committed to the previewed stage, so a
        scene change can keep drawing the outgoing stage until it is black.
        Empty until a preview has committed one. */
    std::optional<std::size_t> preview_shown_scene;

    std::optional<std::size_t> preview_shown_line;

    std::size_t stage_scene = SIZE_MAX;
    std::size_t stage_line = SIZE_MAX;

    /** The line whose dialogue scroll offset is held, so a new line starts at
        the top while editing a long line keeps its position. */
    std::size_t dialogue_scroll_scene = SIZE_MAX;

    std::size_t dialogue_scroll_line = SIZE_MAX;
    std::uint64_t voice_token = 0;
    std::size_t voice_total = 0;
    std::size_t voice_done = 0;
    std::uint64_t music_options_key = 0;
    std::uint64_t scene_options_key = 0;
    std::uint64_t speaker_options_key = 0;
    std::uint64_t tone_options_key = 0;
    std::size_t text_scene = SIZE_MAX;
    std::size_t text_line = SIZE_MAX;

    /** The preview line whose playback was last started; empty once a stop or a
        line change asks for a fresh start, so the same line can play again. */
    std::optional<std::size_t> played_token;

    /** The typewriter of the previewed line and the line it belongs to, so a
        new line restarts the reveal. */
    typewriter preview_typer;

    /** Background decoding of the current preview or audition voice. */
    std::shared_ptr<script_edit::preview_voice_job> voice_job;

    /** The threads behind `voice_job`; the editor holds them, so closing it
        joins a decode that still runs instead of leaving it detached. Created
        on the first preview and shared by copies of this state. */
    std::shared_ptr<engine::core::background_task_set> voice_decoders;

    /** The script editor's dropdown labels, shared with their option panels
        while open; each key folds the data and language they were built from,
        so an edit elsewhere rebuilds only the affected list. */
    std::shared_ptr<const std::vector<std::string>> music_options;

    std::shared_ptr<const std::vector<std::string>> scene_options;
    std::shared_ptr<const std::vector<std::string>> speaker_options;
    std::shared_ptr<const std::vector<std::string>> tone_options;

    /** The cache keys the mask keeps black until they settled, so a preview
        never reveals a stage whose images are still decoding. */
    std::vector<std::string> preview_assets;

    /** The stage sprites of the shown line, animated like the played stage. */
    std::vector<script_stage_actor> stage_actors;

    std::string create_error;
    std::string rename_error;
    std::string stage_background;
    std::string background_src;
    std::string message;
    std::string voice_status;

    /** The edited text of the selected line, kept while the keyboard types. */
    std::string line_text;

    std::string preview_music_path;
    struct stage_fade stage_fade;

    /** The decoded size of each preview sprite texture, so a sprite that did
        not change is not measured again. */
    std::unordered_map<engine::gpu::texture_id, std::pair<int, int>>
        preview_sprite_sizes;

    /** The speaker cards' dropdown labels; see `script_actor_options`. */
    script_actor_options actor_options;

    video_export_session video_export;

    /** The online API dialogs opened from the voice panel. */
    online_api_state online_api;

    int create_map_index = 0;

    /** Frame rate of the offscreen render, so export pacing counts frames
        instead of accumulating a float delta that drifts off the timeline. */
    int export_frame_rate = 30;

    int preview_typer_frames = 0;
    int preview_voice_frames = 0;
    int preview_delay_frames = 0;
    float preview_timer = 0.0F;

    /** The script scene the preview voice is treated as spoken in, so its
        reverberation matches the played stage. */
    int voice_source_scene = -1;

    voice_preview_mode voice_mode = voice_preview_mode::None;
    float voice_remaining = 0.0F;
    engine::gpu::texture_id background_texture = engine::gpu::texture_none;
    int background_width = 0;
    int background_height = 0;
    float saved_hold = 0.0F;
    int delete_target = 0;

    /** The pointer position that last changed the chrome visibility. */
    float chrome_mouse_x = 0.0F;

    float chrome_mouse_y = 0.0F;
    fade chrome{.current = 1.0F, .target = 1.0F, .speed = 8.0F};
    fade message_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade delete_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /** The script list's creation dialog, map binding and edit buffer. */
    fade create_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /** The script list's rename dialog and its edit buffer. */
    fade rename_modal{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /** The "saved" readout and the pending delete confirmation. */
    fade saved{.current = 0.0F, .target = 0.0F, .speed = 6.0F};

    preview_black black;

    /** The option panel box drawn last frame, so a press on an option does not
        reach the control behind it; cleared every frame by the panel pass. */
    engine::ui::rect dropdown_area{};

    /** Chrome opacity target: 1 over UI, 0 over the central stage. */
    bool chrome_visible = true;

    bool create_map_open = false;
    bool create_focus = false;
    bool rename_focus = false;
    bool preview_active = false;
    bool preview_scene_only = false;

    /** Set on the offscreen preview the exporter drives: live audio stays
        silent and every line runs for its prepared timeline duration. */
    bool export_mode = false;

    bool stage_initialized = false;
    bool voice_pending = false;
    bool voice_finished = false;
    bool voice_busy = false;
    bool music_open = false;

    /** The voice panel's tone dropdown, hidden when the backend has no tone. */
    bool tone_open = false;

    bool scene_open = false;
    bool speaker_open = false;
    bool chrome_was_visible = true;
    std::array<std::array<bool, 3>, 4> actor_open{};
    std::array<char, data::name_capacity> create_name{};
    std::array<char, data::name_capacity> rename_name{};
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STATE_SCRIPT_H
