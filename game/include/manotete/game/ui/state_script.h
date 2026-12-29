#ifndef MANO_GAME_UI_STATE_SCRIPT_H
#define MANO_GAME_UI_STATE_SCRIPT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/online_api_dialog_types.h"

#define MANO_SCRIPT_STATE_TEXT_CAPACITY 64U
#define MANO_SCRIPT_STATE_MESSAGE_CAPACITY 256U
#define MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT 8U

/// The black mask a script preview fades through.
typedef enum mano_preview_black_phase {
    MANO_PREVIEW_BLACK_PHASE_NONE = 0,
    MANO_PREVIEW_BLACK_PHASE_COVER,
    MANO_PREVIEW_BLACK_PHASE_HOLD,
    MANO_PREVIEW_BLACK_PHASE_REVEAL
} mano_preview_black_phase_t;

typedef struct mano_preview_black {
    mano_preview_black_phase_t phase;
    float alpha;
    float held;
    bool closing;
} mano_preview_black_t;

/// @return True while the mask covers the editor and blocks input.
bool mano_preview_black_blocking(const mano_preview_black_t *black);

/// A stage-only black fade shown while the editor switches scenes.
typedef enum mano_stage_fade_phase {
    MANO_STAGE_FADE_PHASE_NONE = 0,
    MANO_STAGE_FADE_PHASE_IN,
    MANO_STAGE_FADE_PHASE_OUT
} mano_stage_fade_phase_t;

typedef struct mano_stage_fade {
    mano_stage_fade_phase_t phase;
    float alpha;
    int frames;
    bool has_scene;
    size_t scene;
    bool has_line;
    size_t line;

    /// Owned text path shown while the fade reaches black; NULL when empty.
    char *background;
} mano_stage_fade_t;

typedef enum mano_voice_preview_mode {
    MANO_VOICE_PREVIEW_MODE_NONE = 0,
    MANO_VOICE_PREVIEW_MODE_LINE,
    MANO_VOICE_PREVIEW_MODE_AUDITION
} mano_voice_preview_mode_t;

/// One staged sprite of the script editor's stage.
typedef struct mano_script_stage_actor {
    char *character_id;
    size_t slot;
    mano_texture_id_t texture;
    bool has_previous_texture;
    mano_texture_id_t previous_texture;
    float expression_fade;
    float alpha;
    float target_alpha;
    float x;
    float x_velocity;
    float target_x;
    int width;
    int height;
    int previous_width;
    int previous_height;
    bool humanoid;
    bool previous_humanoid;
} mano_script_stage_actor_t;

typedef struct mano_script_stage_actors {
    mano_script_stage_actor_t *items;
    size_t count;
    size_t capacity;
} mano_script_stage_actors_t;

typedef struct mano_script_actor_expression_cache {
    uint64_t key;
    mano_text_list_t labels;
} mano_script_actor_expression_cache_t;

/// Cached dropdown labels of the speaker cards.
typedef struct mano_script_actor_options {
    uint64_t characters_key;
    uint64_t positions_key;
    mano_text_list_t characters;
    mano_text_list_t positions;
    mano_script_actor_expression_cache_t *expressions;
    size_t expression_count;
    size_t expression_capacity;
    size_t expression_turn;
    mano_text_list_t no_expressions;
} mano_script_actor_options_t;

/// Offscreen video export settings and running progress.
typedef struct mano_video_export_session {
    bool settings_open;
    bool resolution_open;
    bool frame_rate_open;
    int resolution;
    int frame_rate;
    char *path;
    void *job;
    bool cancelling;
    bool input_seen;
    mano_fade_t settings;
    mano_fade_t progress;
    char *progress_title;
    float shown;
    bool overwrite_pending;
    mano_fade_t overwrite;
} mano_video_export_session_t;

/// The script editor's view state; an aggregate POD owned by the game.
/// `mano_script_state_reset` initializes it and `mano_script_state_destroy`
/// releases its owned fields.
typedef struct mano_script_state {
    bool has_synced_script;
    size_t synced_script;
    size_t scene_index;
    size_t line_index;
    size_t rename_index;
    size_t preview_line;
    size_t preview_end;
    bool has_preview_typer_line;
    size_t preview_typer_line;
    bool has_preview_shown_scene;
    size_t preview_shown_scene;
    bool has_preview_shown_line;
    size_t preview_shown_line;
    bool has_stage_scene;
    size_t stage_scene;
    bool has_stage_line;
    size_t stage_line;
    bool has_dialogue_scroll_scene;
    size_t dialogue_scroll_scene;
    bool has_dialogue_scroll_line;
    size_t dialogue_scroll_line;
    uint64_t voice_token;
    size_t voice_total;
    size_t voice_done;
    uint64_t music_options_key;
    uint64_t scene_options_key;
    uint64_t speaker_options_key;
    uint64_t tone_options_key;
    bool has_text_scene;
    size_t text_scene;
    bool has_text_line;
    size_t text_line;
    bool has_text_scene_value;
    size_t text_scene_value;
    bool has_text_line_value;
    size_t text_line_value;
    bool has_played_token;
    size_t played_token;
    int create_map_index;
    int preview_typer_frames;
    int preview_voice_frames;
    int preview_delay_frames;
    int export_frame_rate;
    int delete_target;
    bool has_voice_source_scene;
    int voice_source_scene;
    float preview_timer;
    float saved_hold;
    float chrome_mouse_x;
    float chrome_mouse_y;
    float voice_remaining;
    float shown;
    int background_width;
    int background_height;
    mano_texture_id_t background_texture;
    mano_voice_preview_mode_t voice_mode;
    mano_rect_t dropdown_area;

    bool preview_active;
    bool preview_scene_only;
    bool export_mode;
    bool stage_initialized;
    bool voice_pending;
    bool voice_finished;
    bool voice_busy;
    bool music_open;
    bool tone_open;
    bool scene_open;
    bool speaker_open;
    bool chrome_visible;
    bool chrome_was_visible;
    bool create_map_open;
    bool create_focus;
    bool rename_focus;
    bool voice_source_echo;
    bool settings_open;
    bool resolution_open;
    bool frame_rate_open;
    bool cancelling;
    bool input_seen;
    bool overwrite_pending;
    bool actor_open[4][3];

    char create_name[MANO_SCRIPT_STATE_TEXT_CAPACITY];
    char rename_name[MANO_SCRIPT_STATE_TEXT_CAPACITY];
    char create_error[MANO_SCRIPT_STATE_MESSAGE_CAPACITY];
    char rename_error[MANO_SCRIPT_STATE_MESSAGE_CAPACITY];
    char stage_background[MANO_SCRIPT_STATE_TEXT_CAPACITY];
    char message[MANO_SCRIPT_STATE_MESSAGE_CAPACITY];
    char voice_status[MANO_SCRIPT_STATE_MESSAGE_CAPACITY];
    char preview_music_path[MANO_SCRIPT_STATE_TEXT_CAPACITY];
    char export_path[MANO_SCRIPT_STATE_TEXT_CAPACITY];
    char progress_title[MANO_SCRIPT_STATE_MESSAGE_CAPACITY];

    mano_preview_black_t black;
    mano_stage_fade_t stage_fade;
    mano_fade_t chrome;
    mano_fade_t message_modal;
    mano_fade_t delete_modal;
    mano_fade_t create_modal;
    mano_fade_t rename_modal;
    mano_fade_t saved;
    mano_fade_t settings_fade;
    mano_fade_t progress_fade;
    mano_fade_t overwrite_fade;
    mano_typewriter_t preview_typer;
    mano_text_buffer_t line_text;
    mano_text_list_t preview_assets;
    mano_script_stage_actors_t stage_actors;
    mano_script_actor_options_t actor_options;
    mano_video_export_session_t video_export;
    mano_online_api_state_t online_api;
    mano_background_task_set_t *voice_decoders;
    mano_text_list_t music_options;
    mano_text_list_t scene_options;
    mano_text_list_t speaker_options;
    mano_text_list_t tone_options;
} mano_script_state_t;

/// Resets `state` to the initial editor state.
void mano_script_state_reset(mano_script_state_t *state);

/// Releases the owned fields of `state` without freeing `state` itself.
void mano_script_state_destroy(mano_script_state_t *state);

/// Reads the current scene and line indices of the editor view.
bool mano_script_state_selection(const mano_script_state_t *state,
                                 size_t *scene_index, size_t *line_index);

/// @return The scene index of the edited dialogue line, or 0 when unset.
size_t mano_script_state_text_scene_value(const mano_script_state_t *state);

/// @return The line index of the edited dialogue line, or 0 when unset.
size_t mano_script_state_text_line_value(const mano_script_state_t *state);

#endif // MANO_GAME_UI_STATE_SCRIPT_H
