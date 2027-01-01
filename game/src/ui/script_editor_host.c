#include "manotete/game/ui/script_editor_host.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/ui_text.h"

struct mano_script_editor_host {
    mano_game_t *owner;
    mano_script_preview_voice_job_t *voice_job;
};

void mano_script_editor_host_destroy_preview_voice_job(
    const mano_script_preview_voice_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->path);
    mano_clip_destroy(job->clip);
    free(job);
}

void mano_script_editor_host_set_preview_voice_job(
    const mano_script_editor_host_t *host,
    const mano_script_preview_voice_job_t *job) {
    if (host == NULL) {
        mano_script_editor_host_destroy_preview_voice_job(job);
        return;
    }

    mano_script_editor_host_destroy_preview_voice_job(host->voice_job);
    ((mano_script_editor_host_t *)host)->voice_job = job;
}

mano_script_preview_voice_job_t *mano_script_editor_host_take_preview_voice_job(
    const mano_script_editor_host_t *host) {
    if (host == NULL) {
        return NULL;
    }

    mano_script_preview_voice_job_t *job = host->voice_job;
    ((mano_script_editor_host_t *)host)->voice_job = NULL;
    return job;
}

mano_script_editor_host_t *mano_script_editor_host_create(mano_game_t *owner) {
    mano_script_editor_host_t *host = malloc(sizeof(*host));

    if (host == NULL) {
        return NULL;
    }

    host->owner = owner;
    host->voice_job = NULL;
    return host;
}

void mano_script_editor_host_destroy(mano_script_editor_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_script_editor_host_destroy_preview_voice_job(host->voice_job);
    free(host);
}

mano_game_t *
mano_script_editor_host_owner(const mano_script_editor_host_t *host) {
    return host->owner;
}

void mano_script_editor_host_enter_edit(const mano_script_editor_host_t *host,
                                        size_t index) {
    if (host != NULL) {
        mano_script_enter_edit(host->owner, index);
    }
}

void mano_script_editor_host_enter_list(const mano_script_editor_host_t *host) {
    if (host != NULL) {
        mano_script_enter_list(host->owner);
    }
}

char *mano_script_strdup(const char *text, size_t size) {
    return text == NULL ? NULL : mano_ui_text_duplicate(text, size);
}

void mano_script_state_reset(mano_script_state_t *state) {
    mano_background_task_set_destroy(state->voice_decoders);
    memset(state, 0, sizeof(*state));
    state->chrome.current = 1.0F;
    state->chrome.target = 1.0F;
    state->chrome.speed = 8.0F;
    state->chrome_visible = true;
    state->chrome_was_visible = true;
    state->message_modal.speed = 8.0F;
    state->delete_modal.speed = 8.0F;
    state->create_modal.speed = 8.0F;
    state->rename_modal.speed = 8.0F;
    state->saved.speed = 6.0F;
    state->settings_fade.speed = 8.0F;
    state->progress_fade.speed = 8.0F;
    state->overwrite_fade.speed = 8.0F;
    state->video_export.resolution = 2;
    state->video_export.frame_rate = 1;
    state->export_frame_rate = 30;
}

#define MANO_STATE_SCALAR(name, type)                                          \
    type mano_script_state_##name(const mano_script_state_t *state) {          \
        return state->name;                                                    \
    }                                                                          \
    void mano_script_state_set_##name(mano_script_state_t *state,              \
                                      type value) {                            \
        state->name = value;                                                   \
    }

#define MANO_STATE_BOOL(name)                                                  \
    bool mano_script_state_##name(const mano_script_state_t *state) {          \
        return state->name;                                                    \
    }                                                                          \
    void mano_script_state_set_##name(mano_script_state_t *state,              \
                                      bool value) {                            \
        state->name = value;                                                   \
    }

#define MANO_STATE_FLAG(name)                                                  \
    bool mano_script_state_has_##name(const mano_script_state_t *state) {      \
        return state->has_##name;                                              \
    }                                                                          \
    void mano_script_state_set_has_##name(mano_script_state_t *state,          \
                                          bool value) {                        \
        state->has_##name = value;                                             \
    }

#define MANO_STATE_OBJECT(name, type)                                          \
    type *mano_script_state_##name(mano_script_state_t *state) {               \
        return &state->name;                                                   \
    }                                                                          \
    const type *mano_script_state_##name##_const(                              \
        const mano_script_state_t *state) {                                    \
        return &state->name;                                                   \
    }

MANO_STATE_SCALAR(scene_index, size_t)
MANO_STATE_SCALAR(line_index, size_t)
MANO_STATE_SCALAR(rename_index, size_t)
MANO_STATE_SCALAR(preview_line, size_t)
MANO_STATE_SCALAR(preview_end, size_t)
MANO_STATE_SCALAR(voice_token, uint64_t)
MANO_STATE_SCALAR(voice_total, size_t)
MANO_STATE_SCALAR(voice_done, size_t)
MANO_STATE_SCALAR(music_options_key, uint64_t)
MANO_STATE_SCALAR(scene_options_key, uint64_t)
MANO_STATE_SCALAR(speaker_options_key, uint64_t)
MANO_STATE_SCALAR(tone_options_key, uint64_t)
MANO_STATE_SCALAR(create_map_index, int)
MANO_STATE_SCALAR(preview_typer_frames, int)
MANO_STATE_SCALAR(preview_voice_frames, int)
MANO_STATE_SCALAR(preview_delay_frames, int)
MANO_STATE_SCALAR(export_frame_rate, int)
MANO_STATE_SCALAR(delete_target, int)
MANO_STATE_SCALAR(preview_timer, float)
MANO_STATE_SCALAR(saved_hold, float)
MANO_STATE_SCALAR(chrome_mouse_x, float)
MANO_STATE_SCALAR(chrome_mouse_y, float)
MANO_STATE_SCALAR(voice_remaining, float)
MANO_STATE_SCALAR(shown, float)
MANO_STATE_SCALAR(background_width, int)
MANO_STATE_SCALAR(background_height, int)
MANO_STATE_SCALAR(background_texture, mano_texture_id_t)
MANO_STATE_SCALAR(voice_mode, mano_voice_preview_mode_t)
MANO_STATE_SCALAR(dropdown_area, mano_rect_t)

MANO_STATE_FLAG(synced_script)
MANO_STATE_FLAG(preview_typer_line)
MANO_STATE_FLAG(preview_shown_scene)
MANO_STATE_FLAG(preview_shown_line)
MANO_STATE_FLAG(stage_scene)
MANO_STATE_FLAG(stage_line)
MANO_STATE_FLAG(dialogue_scroll_scene)
MANO_STATE_FLAG(dialogue_scroll_line)
MANO_STATE_FLAG(played_token)
MANO_STATE_FLAG(voice_source_scene)
MANO_STATE_BOOL(preview_active)
MANO_STATE_BOOL(preview_scene_only)
MANO_STATE_BOOL(export_mode)
MANO_STATE_BOOL(stage_initialized)
MANO_STATE_BOOL(voice_pending)
MANO_STATE_BOOL(voice_finished)
MANO_STATE_BOOL(voice_busy)
MANO_STATE_BOOL(music_open)
MANO_STATE_BOOL(tone_open)
MANO_STATE_BOOL(scene_open)
MANO_STATE_BOOL(speaker_open)
MANO_STATE_BOOL(chrome_visible)
MANO_STATE_BOOL(chrome_was_visible)
MANO_STATE_BOOL(create_map_open)
MANO_STATE_BOOL(create_focus)
MANO_STATE_BOOL(rename_focus)
MANO_STATE_BOOL(voice_source_echo)
MANO_STATE_BOOL(settings_open)
MANO_STATE_BOOL(resolution_open)
MANO_STATE_BOOL(frame_rate_open)
MANO_STATE_BOOL(cancelling)
MANO_STATE_BOOL(input_seen)
MANO_STATE_BOOL(overwrite_pending)

#undef MANO_STATE_SCALAR
#undef MANO_STATE_BOOL
#undef MANO_STATE_FLAG

#define MANO_STATE_OPTIONAL(name, type)                                        \
    type mano_script_state_##name##_value(const mano_script_state_t *state) {  \
        return state->name;                                                    \
    }                                                                          \
    void mano_script_state_set_##name##_value(mano_script_state_t *state,      \
                                              type value) {                    \
        state->name = value;                                                   \
    }

MANO_STATE_OPTIONAL(synced_script, size_t)
MANO_STATE_OPTIONAL(preview_typer_line, size_t)
MANO_STATE_OPTIONAL(preview_shown_scene, size_t)
MANO_STATE_OPTIONAL(preview_shown_line, size_t)
MANO_STATE_OPTIONAL(stage_scene, size_t)
MANO_STATE_OPTIONAL(stage_line, size_t)
MANO_STATE_OPTIONAL(dialogue_scroll_scene, size_t)
MANO_STATE_OPTIONAL(dialogue_scroll_line, size_t)
MANO_STATE_OPTIONAL(played_token, size_t)
MANO_STATE_OPTIONAL(voice_source_scene, int)

#undef MANO_STATE_OPTIONAL

bool mano_script_state_has_text_scene(const mano_script_state_t *state) {
    return state->has_text_scene_value;
}

void mano_script_state_set_has_text_scene(mano_script_state_t *state,
                                          bool value) {
    state->has_text_scene_value = value;
}

void mano_script_state_set_text_scene_value(mano_script_state_t *state,
                                            size_t value) {
    state->has_text_scene_value = true;
    state->text_scene_value = value;
}

bool mano_script_state_has_text_line(const mano_script_state_t *state) {
    return state->has_text_line_value;
}

void mano_script_state_set_has_text_line(mano_script_state_t *state,
                                         bool value) {
    state->has_text_line_value = value;
}

void mano_script_state_set_text_line_value(mano_script_state_t *state,
                                           size_t value) {
    state->has_text_line_value = true;
    state->text_line_value = value;
}

#define MANO_STATE_BOOL_REF(name)                                              \
    bool *mano_script_state_##name##_ref(mano_script_state_t *state) {         \
        return &state->name;                                                   \
    }

MANO_STATE_BOOL_REF(music_open)
MANO_STATE_BOOL_REF(scene_open)
MANO_STATE_BOOL_REF(speaker_open)
MANO_STATE_BOOL_REF(tone_open)
MANO_STATE_BOOL_REF(create_map_open)

#undef MANO_STATE_BOOL_REF

mano_rect_t *mano_script_state_dropdown_area_ref(mano_script_state_t *state) {
    return &state->dropdown_area;
}

bool mano_script_state_actor_open(const mano_script_state_t *state, size_t row,
                                  size_t field) {
    return row < 4 && field < 3 && state->actor_open[row][field];
}

void mano_script_state_set_actor_open(mano_script_state_t *state, size_t row,
                                      size_t field, bool value) {
    if (row < 4 && field < 3) {
        state->actor_open[row][field] = value;
    }
}

MANO_STATE_OBJECT(black, mano_preview_black_t)
MANO_STATE_OBJECT(stage_fade, mano_stage_fade_t)
MANO_STATE_OBJECT(chrome, mano_fade_t)
MANO_STATE_OBJECT(message_modal, mano_fade_t)
MANO_STATE_OBJECT(delete_modal, mano_fade_t)
MANO_STATE_OBJECT(create_modal, mano_fade_t)
MANO_STATE_OBJECT(rename_modal, mano_fade_t)
MANO_STATE_OBJECT(saved, mano_fade_t)
MANO_STATE_OBJECT(settings_fade, mano_fade_t)
MANO_STATE_OBJECT(progress_fade, mano_fade_t)
MANO_STATE_OBJECT(overwrite_fade, mano_fade_t)
MANO_STATE_OBJECT(preview_typer, mano_typewriter_t)
MANO_STATE_OBJECT(line_text, mano_text_buffer_t)
MANO_STATE_OBJECT(preview_assets, mano_text_list_t)
MANO_STATE_OBJECT(stage_actors, mano_script_stage_actors_t)
MANO_STATE_OBJECT(actor_options, mano_script_actor_options_t)
MANO_STATE_OBJECT(video_export, mano_video_export_session_t)
MANO_STATE_OBJECT(online_api, mano_online_api_state_t)

mano_background_task_set_t **
mano_script_state_voice_decoders(mano_script_state_t *state) {
    return &state->voice_decoders;
}

mano_background_task_set_t *const *
mano_script_state_voice_decoders_const(const mano_script_state_t *state) {
    return &state->voice_decoders;
}

MANO_STATE_OBJECT(music_options, mano_text_list_t)
MANO_STATE_OBJECT(scene_options, mano_text_list_t)
MANO_STATE_OBJECT(speaker_options, mano_text_list_t)
MANO_STATE_OBJECT(tone_options, mano_text_list_t)

#undef MANO_STATE_OBJECT

static void mano_script_state_copy(char *dest, size_t capacity,
                                   const char *text, size_t size) {
    if (capacity == 0) {
        return;
    }

    if (text == NULL) {
        size = 0;
    }

    if (size >= capacity) {
        size = capacity - 1;
    }

    memcpy(dest, text, size);
    dest[size] = '\0';
}

#define MANO_STATE_TEXT(name)                                                  \
    const char *mano_script_state_##name(const mano_script_state_t *state) {   \
        return state->name;                                                    \
    }                                                                          \
    void mano_script_state_set_##name(mano_script_state_t *state,              \
                                      const char *text, size_t size) {         \
        mano_script_state_copy(state->name, sizeof(state->name), text, size);  \
    }

MANO_STATE_TEXT(create_name)
MANO_STATE_TEXT(rename_name)
MANO_STATE_TEXT(create_error)
MANO_STATE_TEXT(rename_error)
MANO_STATE_TEXT(stage_background)
MANO_STATE_TEXT(message)
MANO_STATE_TEXT(voice_status)
MANO_STATE_TEXT(preview_music_path)
MANO_STATE_TEXT(export_path)
MANO_STATE_TEXT(progress_title)

#undef MANO_STATE_TEXT

void mano_script_editor_host_draw_script_edit_panels(
    const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    if (state != NULL && frame != NULL) {
        mano_script_edit_draw_panels(game, state, frame);
    }
}

bool mano_script_editor_host_escape(const mano_script_editor_host_t *host) {
    return mano_script_escape(mano_script_editor_host_owner(host));
}

void mano_script_editor_host_prefetch(const mano_script_editor_host_t *host,
                                      const mano_text_list_t *paths) {
    if (host != NULL && paths != NULL) {
        mano_script_prefetch(mano_script_editor_host_owner(host), paths);
    }
}

bool mano_script_editor_host_ready(const mano_script_editor_host_t *host,
                                   const mano_text_list_t *paths) {
    return host != NULL && paths != NULL &&
           mano_script_paths_ready(mano_script_editor_host_owner(host), paths);
}

void mano_script_editor_host_reset_column_scroll(
    const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    if (state != NULL && frame != NULL) {
        mano_script_edit_reset_column_scroll(state, frame);
    }
}

mano_text_list_t
mano_script_editor_host_scene_paths(const mano_script_editor_host_t *host,
                                    size_t scene) {
    return mano_script_scene_paths(mano_script_editor_host_owner(host), scene);
}

mano_text_list_t
mano_script_editor_host_script_paths(const mano_script_editor_host_t *host) {
    return mano_script_paths(mano_script_editor_host_owner(host));
}
