#ifndef MANO_GAME_UI_SCRIPT_EDITOR_HOST_H
#define MANO_GAME_UI_SCRIPT_EDITOR_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/clip.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/state_script.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_character mano_character_t;
typedef struct mano_script_editor_host mano_script_editor_host_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_typewriter mano_typewriter_t;

typedef struct mano_script_character_choice_list
    mano_script_character_choice_list_t;

typedef struct mano_background_task_set mano_background_task_set_t;

typedef struct mano_script_edit_speaker_field {
    size_t row;
    size_t field;
} mano_script_edit_speaker_field_t;

typedef struct mano_script_edit_add_actor_place {
    float x;
    float width;
    float bottom;
} mano_script_edit_add_actor_place_t;

typedef struct mano_script_edit_voice_scene {
    bool has_index;
    int index;
    bool indoor_echo;
} mano_script_edit_voice_scene_t;

/// Creates the script editor UI host bound to `owner`; release with
/// `mano_script_editor_host_destroy`.
mano_script_editor_host_t *mano_script_editor_host_create(mano_game_t *owner);

/// Releases `host`; NULL is a no-op.
void mano_script_editor_host_destroy(mano_script_editor_host_t *host);

mano_game_t *
mano_script_editor_host_owner(const mano_script_editor_host_t *host);

/// Moves the preview to its next line, ending it after the last one.
void mano_script_editor_host_advance_preview(
    const mano_script_editor_host_t *host);

/// Points one actor slot at the option at `index` of its dropdown.
void mano_script_editor_host_apply_actor_change(
    const mano_script_editor_host_t *host,
    mano_script_edit_speaker_field_t target, int index);

/// Starts the stage preview; the mask holds black until its images are in VRAM.
void mano_script_editor_host_begin_preview(
    const mano_script_editor_host_t *host, bool scene_only);

/// @return The map the script binds to, or NULL when it has none or is missing.
const mano_map_t *
mano_script_editor_host_bound_map(const mano_script_editor_host_t *host);

/// @return The character with `id`, or NULL when the project has none.
const mano_character_t *
mano_script_editor_host_character_by_id(const mano_script_editor_host_t *host,
                                        const char *id, size_t id_size);

/// The cast a script edit offers, snapshot entries first and library-only ones
/// after, deduplicated by id; the caller releases the list.
mano_script_character_choice_list_t mano_script_editor_host_character_choices(
    const mano_script_editor_host_t *host);

/// @return The script the editor is showing, or NULL when it vanished.
mano_script_document_t *
mano_script_editor_host_current_script(const mano_script_editor_host_t *host);

/// Draws the speaking-character cards below the props block; `y` is the column
/// cursor, which the cards advance.
void mano_script_editor_host_draw_actors(const mano_script_editor_host_t *host,
                                         mano_frame_t *frame, mano_rect_t view,
                                         mano_script_state_t *state,
                                         float alpha, mano_rect_t content,
                                         float *y);

void mano_script_editor_host_draw_add_actor(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    mano_script_state_t *state, float alpha,
    mano_script_edit_add_actor_place_t place);

void mano_script_editor_host_draw_bars(const mano_script_editor_host_t *host,
                                       mano_frame_t *frame,
                                       mano_script_state_t *state, float alpha);

void mano_script_editor_host_draw_create(const mano_script_editor_host_t *host,
                                         mano_frame_t *frame,
                                         mano_script_state_t *state,
                                         float opacity, bool interactive);

void mano_script_editor_host_draw_delete(const mano_script_editor_host_t *host,
                                         mano_frame_t *frame,
                                         mano_script_state_t *state,
                                         bool interactive);

void mano_script_editor_host_draw_left_column(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    mano_script_state_t *state, float alpha);

void mano_script_editor_host_draw_rename(const mano_script_editor_host_t *host,
                                         mano_frame_t *frame,
                                         mano_script_state_t *state,
                                         float opacity, bool interactive);

void mano_script_editor_host_draw_script_delete(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    bool interactive);

void mano_script_editor_host_draw_script_dialogue(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    const mano_script_line_t *line, const mano_typewriter_t *typer);

void mano_script_editor_host_draw_script_edit(
    const mano_script_editor_host_t *host);

void mano_script_editor_host_draw_script_edit_panels(
    const mano_script_editor_host_t *host);

void mano_script_editor_host_draw_script_edit_stage(
    const mano_script_editor_host_t *host);

void mano_script_editor_host_draw_script_list(
    const mano_script_editor_host_t *host);

void mano_script_editor_host_draw_script_message(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    bool interactive);

void mano_script_editor_host_draw_script_preview_black(
    const mano_script_editor_host_t *host);

void mano_script_editor_host_draw_stage_background(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    mano_script_state_t *state, const char *path);

void mano_script_editor_host_draw_stage_sprites(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    mano_script_state_t *state, const mano_script_line_t *line, float opacity);

void mano_script_editor_host_draw_top_bar(const mano_script_editor_host_t *host,
                                          mano_frame_t *frame,
                                          mano_script_state_t *state,
                                          float alpha);

void mano_script_editor_host_draw_voice_actions(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    mano_script_state_t *state, float alpha, mano_rect_t content, float top,
    mano_script_line_t *line);

void mano_script_editor_host_end_preview(const mano_script_editor_host_t *host);

void mano_script_editor_host_enter_edit(const mano_script_editor_host_t *host,
                                        size_t index);

void mano_script_editor_host_enter_list(const mano_script_editor_host_t *host);

bool mano_script_editor_host_escape(const mano_script_editor_host_t *host);

mano_text_list_t mano_script_editor_host_expression_choices(
    const mano_script_editor_host_t *host, const char *character_id,
    size_t character_id_size);

void mano_script_editor_host_mark_saved(const mano_script_editor_host_t *host);

void mano_script_editor_host_open_delete(const mano_script_editor_host_t *host,
                                         int target);

void mano_script_editor_host_play_line_music(
    const mano_script_editor_host_t *host, mano_script_state_t *state,
    const mano_map_t *map, const mano_script_line_t *line);

void mano_script_editor_host_prefetch(const mano_script_editor_host_t *host,
                                      const mano_text_list_t *paths);

bool mano_script_editor_host_preview_available(
    const mano_script_editor_host_t *host, bool scene_only);

bool mano_script_editor_host_ready(const mano_script_editor_host_t *host,
                                   const mano_text_list_t *paths);

void mano_script_editor_host_request_rename(
    const mano_script_editor_host_t *host, mano_script_state_t *state);

uint64_t mano_script_editor_host_request_voice_preview(
    const mano_script_editor_host_t *host, mano_script_state_t *state,
    const char *relative, mano_script_edit_voice_scene_t scene);

void mano_script_editor_host_reset_column_scroll(
    const mano_script_editor_host_t *host);

void mano_script_editor_host_run_line_op(const mano_script_editor_host_t *host,
                                         mano_script_edit_op_t op);

void mano_script_editor_host_run_scene_op(const mano_script_editor_host_t *host,
                                          mano_script_edit_op_t op);

void mano_script_editor_host_save_script(const mano_script_editor_host_t *host);

mano_script_edit_voice_scene_t
mano_script_editor_host_scene_of(const mano_script_editor_host_t *host,
                                 size_t scene_index);

mano_text_list_t
mano_script_editor_host_scene_paths(const mano_script_editor_host_t *host,
                                    size_t scene);

mano_text_list_t
mano_script_editor_host_script_paths(const mano_script_editor_host_t *host);

mano_script_line_t *
mano_script_editor_host_selected_line(const mano_script_editor_host_t *host);

mano_script_scene_entry_t *
mano_script_editor_host_selected_scene(const mano_script_editor_host_t *host);

void mano_script_editor_host_start_preview_line(
    const mano_script_editor_host_t *host, mano_script_state_t *state,
    const mano_map_t *map, size_t scene, const mano_script_line_t *line);

void mano_script_editor_host_stop_voice_preview(
    const mano_script_editor_host_t *host, mano_script_state_t *state);

void mano_script_editor_host_update_preview_black(
    const mano_script_editor_host_t *host, mano_script_state_t *state,
    float delta);

void mano_script_editor_host_update_voice_preview(
    const mano_script_editor_host_t *host, mano_script_state_t *state,
    float delta);

/// One asynchronously decoded voice preview clip, owned by the editor host
/// until its result is consumed on the main thread.
typedef struct mano_script_preview_voice_job {
    char *path;
    mano_clip_t *clip;
    bool ok;
    bool done;
} mano_script_preview_voice_job_t;

/// Releases `job` and every block it owns; NULL is a no-op.
void mano_script_editor_host_destroy_preview_voice_job(
    mano_script_preview_voice_job_t *job);

/// Stores `job` on `host`, replacing and releasing any previous one.
void mano_script_editor_host_set_preview_voice_job(
    const mano_script_editor_host_t *host,
    mano_script_preview_voice_job_t *job);

/// @return The pending job and clears the host's slot, or NULL.
mano_script_preview_voice_job_t *mano_script_editor_host_take_preview_voice_job(
    const mano_script_editor_host_t *host);

/// Duplicates `size` bytes at `text` into a malloc block; the caller frees it.
/// @return NULL on NULL text or allocation failure.
char *mano_script_strdup(const char *text, size_t size);

/// Resets `state` to the initial editor state; the caller owns the allocation.
void mano_script_state_reset(mano_script_state_t *state);

// Accessors isolating the shared script state layout from the screen logic.
// Only `script_editor_host.c` reads the fields of `mano_script_state_t`.
#define MANO_SCRIPT_STATE_ACCESS(name, type)                                   \
    type mano_script_state_##name(const mano_script_state_t *state);           \
    void mano_script_state_set_##name(mano_script_state_t *state, type value)

MANO_SCRIPT_STATE_ACCESS(scene_index, size_t);

MANO_SCRIPT_STATE_ACCESS(line_index, size_t);
MANO_SCRIPT_STATE_ACCESS(rename_index, size_t);
MANO_SCRIPT_STATE_ACCESS(preview_line, size_t);
MANO_SCRIPT_STATE_ACCESS(preview_end, size_t);
MANO_SCRIPT_STATE_ACCESS(voice_token, uint64_t);
MANO_SCRIPT_STATE_ACCESS(voice_total, size_t);
MANO_SCRIPT_STATE_ACCESS(voice_done, size_t);
MANO_SCRIPT_STATE_ACCESS(music_options_key, uint64_t);
MANO_SCRIPT_STATE_ACCESS(scene_options_key, uint64_t);
MANO_SCRIPT_STATE_ACCESS(speaker_options_key, uint64_t);
MANO_SCRIPT_STATE_ACCESS(tone_options_key, uint64_t);
MANO_SCRIPT_STATE_ACCESS(create_map_index, int);
MANO_SCRIPT_STATE_ACCESS(preview_typer_frames, int);
MANO_SCRIPT_STATE_ACCESS(preview_voice_frames, int);
MANO_SCRIPT_STATE_ACCESS(preview_delay_frames, int);
MANO_SCRIPT_STATE_ACCESS(export_frame_rate, int);
MANO_SCRIPT_STATE_ACCESS(delete_target, int);

MANO_SCRIPT_STATE_ACCESS(preview_timer, float);
MANO_SCRIPT_STATE_ACCESS(saved_hold, float);
MANO_SCRIPT_STATE_ACCESS(chrome_mouse_x, float);
MANO_SCRIPT_STATE_ACCESS(chrome_mouse_y, float);
MANO_SCRIPT_STATE_ACCESS(voice_remaining, float);
MANO_SCRIPT_STATE_ACCESS(shown, float);
MANO_SCRIPT_STATE_ACCESS(background_width, int);
MANO_SCRIPT_STATE_ACCESS(background_height, int);
MANO_SCRIPT_STATE_ACCESS(background_texture, mano_texture_id_t);
MANO_SCRIPT_STATE_ACCESS(voice_mode, mano_voice_preview_mode_t);
MANO_SCRIPT_STATE_ACCESS(dropdown_area, mano_rect_t);

#define MANO_SCRIPT_STATE_BOOL(name)                                           \
    bool mano_script_state_##name(const mano_script_state_t *state);           \
    void mano_script_state_set_##name(mano_script_state_t *state, bool value)

#define MANO_SCRIPT_STATE_FLAG(name)                                           \
    bool mano_script_state_has_##name(const mano_script_state_t *state);       \
    void mano_script_state_set_has_##name(mano_script_state_t *state,          \
                                          bool value)

MANO_SCRIPT_STATE_FLAG(synced_script);

MANO_SCRIPT_STATE_FLAG(preview_typer_line);
MANO_SCRIPT_STATE_FLAG(preview_shown_scene);
MANO_SCRIPT_STATE_FLAG(preview_shown_line);
MANO_SCRIPT_STATE_FLAG(stage_scene);
MANO_SCRIPT_STATE_FLAG(stage_line);
MANO_SCRIPT_STATE_FLAG(dialogue_scroll_scene);
MANO_SCRIPT_STATE_FLAG(dialogue_scroll_line);
MANO_SCRIPT_STATE_FLAG(played_token);
MANO_SCRIPT_STATE_FLAG(voice_source_scene);

#define MANO_SCRIPT_STATE_OPTIONAL(name, type)                                 \
    type mano_script_state_##name##_value(const mano_script_state_t *state);   \
    void mano_script_state_set_##name##_value(mano_script_state_t *state,      \
                                              type value)

MANO_SCRIPT_STATE_OPTIONAL(synced_script, size_t);

MANO_SCRIPT_STATE_OPTIONAL(preview_typer_line, size_t);
MANO_SCRIPT_STATE_OPTIONAL(preview_shown_scene, size_t);
MANO_SCRIPT_STATE_OPTIONAL(preview_shown_line, size_t);
MANO_SCRIPT_STATE_OPTIONAL(stage_scene, size_t);
MANO_SCRIPT_STATE_OPTIONAL(stage_line, size_t);
MANO_SCRIPT_STATE_OPTIONAL(dialogue_scroll_scene, size_t);
MANO_SCRIPT_STATE_OPTIONAL(dialogue_scroll_line, size_t);
MANO_SCRIPT_STATE_OPTIONAL(played_token, size_t);
MANO_SCRIPT_STATE_OPTIONAL(voice_source_scene, int);

MANO_SCRIPT_STATE_BOOL(preview_active);
MANO_SCRIPT_STATE_BOOL(preview_scene_only);
MANO_SCRIPT_STATE_BOOL(export_mode);
MANO_SCRIPT_STATE_BOOL(stage_initialized);
MANO_SCRIPT_STATE_BOOL(voice_pending);
MANO_SCRIPT_STATE_BOOL(voice_finished);
MANO_SCRIPT_STATE_BOOL(voice_busy);
MANO_SCRIPT_STATE_BOOL(music_open);
MANO_SCRIPT_STATE_BOOL(tone_open);
MANO_SCRIPT_STATE_BOOL(scene_open);
MANO_SCRIPT_STATE_BOOL(speaker_open);
MANO_SCRIPT_STATE_BOOL(chrome_visible);
MANO_SCRIPT_STATE_BOOL(chrome_was_visible);
MANO_SCRIPT_STATE_BOOL(create_map_open);
MANO_SCRIPT_STATE_BOOL(create_focus);
MANO_SCRIPT_STATE_BOOL(rename_focus);
MANO_SCRIPT_STATE_BOOL(voice_source_echo);
MANO_SCRIPT_STATE_BOOL(settings_open);
MANO_SCRIPT_STATE_BOOL(resolution_open);
MANO_SCRIPT_STATE_BOOL(frame_rate_open);
MANO_SCRIPT_STATE_BOOL(cancelling);
MANO_SCRIPT_STATE_BOOL(input_seen);
MANO_SCRIPT_STATE_BOOL(overwrite_pending);

#undef MANO_SCRIPT_STATE_ACCESS
#undef MANO_SCRIPT_STATE_BOOL
#undef MANO_SCRIPT_STATE_FLAG
#undef MANO_SCRIPT_STATE_OPTIONAL

// The landed `mano_script_state_t` exposes `text_scene`/`text_line` as
// `has_*_value` + `*_value`; these complete the read-only accessors it
// declares.
bool mano_script_state_has_text_scene(const mano_script_state_t *state);

void mano_script_state_set_has_text_scene(mano_script_state_t *state,
                                          bool value);

void mano_script_state_set_text_scene_value(mano_script_state_t *state,
                                            size_t value);

bool mano_script_state_has_text_line(const mano_script_state_t *state);

void mano_script_state_set_has_text_line(mano_script_state_t *state,
                                         bool value);

void mano_script_state_set_text_line_value(mano_script_state_t *state,
                                           size_t value);

bool *mano_script_state_music_open_ref(mano_script_state_t *state);
bool *mano_script_state_scene_open_ref(mano_script_state_t *state);
bool *mano_script_state_speaker_open_ref(mano_script_state_t *state);
bool *mano_script_state_tone_open_ref(mano_script_state_t *state);
bool *mano_script_state_create_map_open_ref(mano_script_state_t *state);
mano_rect_t *mano_script_state_dropdown_area_ref(mano_script_state_t *state);

bool mano_script_state_actor_open(const mano_script_state_t *state, size_t row,
                                  size_t field);

void mano_script_state_set_actor_open(mano_script_state_t *state, size_t row,
                                      size_t field, bool value);

mano_preview_black_t *mano_script_state_black(mano_script_state_t *state);
mano_stage_fade_t *mano_script_state_stage_fade(mano_script_state_t *state);
mano_fade_t *mano_script_state_chrome(mano_script_state_t *state);
mano_fade_t *mano_script_state_message_modal(mano_script_state_t *state);
mano_fade_t *mano_script_state_delete_modal(mano_script_state_t *state);
mano_fade_t *mano_script_state_create_modal(mano_script_state_t *state);
mano_fade_t *mano_script_state_rename_modal(mano_script_state_t *state);
mano_fade_t *mano_script_state_saved(mano_script_state_t *state);
mano_fade_t *mano_script_state_settings_fade(mano_script_state_t *state);
mano_fade_t *mano_script_state_progress_fade(mano_script_state_t *state);
mano_fade_t *mano_script_state_overwrite_fade(mano_script_state_t *state);
mano_typewriter_t *mano_script_state_preview_typer(mano_script_state_t *state);
mano_text_buffer_t *mano_script_state_line_text(mano_script_state_t *state);
mano_text_list_t *mano_script_state_preview_assets(mano_script_state_t *state);

mano_script_stage_actors_t *
mano_script_state_stage_actors(mano_script_state_t *state);

mano_script_actor_options_t *
mano_script_state_actor_options(mano_script_state_t *state);

mano_video_export_session_t *
mano_script_state_video_export(mano_script_state_t *state);

mano_online_api_state_t *
mano_script_state_online_api(mano_script_state_t *state);

mano_background_task_set_t **
mano_script_state_voice_decoders(mano_script_state_t *state);

mano_text_list_t *mano_script_state_music_options(mano_script_state_t *state);
mano_text_list_t *mano_script_state_scene_options(mano_script_state_t *state);
mano_text_list_t *mano_script_state_speaker_options(mano_script_state_t *state);
mano_text_list_t *mano_script_state_tone_options(mano_script_state_t *state);

#define MANO_SCRIPT_STATE_OBJECT_CONST(name, type)                             \
    const type *mano_script_state_##name##_const(                              \
        const mano_script_state_t *state)

MANO_SCRIPT_STATE_OBJECT_CONST(black, mano_preview_black_t);

MANO_SCRIPT_STATE_OBJECT_CONST(stage_fade, mano_stage_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(chrome, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(message_modal, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(delete_modal, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(create_modal, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(rename_modal, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(saved, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(settings_fade, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(progress_fade, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(overwrite_fade, mano_fade_t);
MANO_SCRIPT_STATE_OBJECT_CONST(preview_typer, mano_typewriter_t);
MANO_SCRIPT_STATE_OBJECT_CONST(line_text, mano_text_buffer_t);
MANO_SCRIPT_STATE_OBJECT_CONST(preview_assets, mano_text_list_t);
MANO_SCRIPT_STATE_OBJECT_CONST(stage_actors, mano_script_stage_actors_t);
MANO_SCRIPT_STATE_OBJECT_CONST(actor_options, mano_script_actor_options_t);
MANO_SCRIPT_STATE_OBJECT_CONST(video_export, mano_video_export_session_t);
MANO_SCRIPT_STATE_OBJECT_CONST(online_api, mano_online_api_state_t);
MANO_SCRIPT_STATE_OBJECT_CONST(music_options, mano_text_list_t);
MANO_SCRIPT_STATE_OBJECT_CONST(scene_options, mano_text_list_t);
MANO_SCRIPT_STATE_OBJECT_CONST(speaker_options, mano_text_list_t);
MANO_SCRIPT_STATE_OBJECT_CONST(tone_options, mano_text_list_t);

#undef MANO_SCRIPT_STATE_OBJECT_CONST

mano_background_task_set_t *const *
mano_script_state_voice_decoders_const(const mano_script_state_t *state);

const char *mano_script_state_create_name(const mano_script_state_t *state);

void mano_script_state_set_create_name(mano_script_state_t *state,
                                       const char *text, size_t size);

const char *mano_script_state_rename_name(const mano_script_state_t *state);

void mano_script_state_set_rename_name(mano_script_state_t *state,
                                       const char *text, size_t size);

const char *mano_script_state_create_error(const mano_script_state_t *state);

void mano_script_state_set_create_error(mano_script_state_t *state,
                                        const char *text, size_t size);

const char *mano_script_state_rename_error(const mano_script_state_t *state);

void mano_script_state_set_rename_error(mano_script_state_t *state,
                                        const char *text, size_t size);

const char *
mano_script_state_stage_background(const mano_script_state_t *state);

void mano_script_state_set_stage_background(mano_script_state_t *state,
                                            const char *text, size_t size);

const char *mano_script_state_message(const mano_script_state_t *state);

void mano_script_state_set_message(mano_script_state_t *state, const char *text,
                                   size_t size);

const char *mano_script_state_voice_status(const mano_script_state_t *state);

void mano_script_state_set_voice_status(mano_script_state_t *state,
                                        const char *text, size_t size);

const char *
mano_script_state_preview_music_path(const mano_script_state_t *state);

void mano_script_state_set_preview_music_path(mano_script_state_t *state,
                                              const char *text, size_t size);

const char *mano_script_state_export_path(const mano_script_state_t *state);

void mano_script_state_set_export_path(mano_script_state_t *state,
                                       const char *text, size_t size);

const char *mano_script_state_progress_title(const mano_script_state_t *state);

void mano_script_state_set_progress_title(mano_script_state_t *state,
                                          const char *text, size_t size);

#endif // MANO_GAME_UI_SCRIPT_EDITOR_HOST_H
