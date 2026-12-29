#include "manotete/game/ui/state.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/state_join.h"
#include "manotete/game/ui/state_script.h"

static char *copy_text(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';
    return copy;
}

void mano_overlay_state_init(mano_overlay_state_t *state) {
    memset(state, 0, sizeof(*state));
    state->busy = (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 9.0F};

    state->error =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 9.0F};

    state->hud_fade =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 8.0F};
}

void mano_overlay_state_destroy(mano_overlay_state_t *state) {
    free(state->error_title);
    free(state->error_message);

    for (size_t index = 0U; index < state->error_queue_count; ++index) {
        free(state->error_queue[index].title);
        free(state->error_queue[index].message);
    }

    free(state->error_queue);
    memset(state, 0, sizeof(*state));
}

bool mano_overlay_state_push_error(mano_overlay_state_t *state,
                                   const char *title, size_t title_size,
                                   const char *message, size_t message_size) {
    if (state->error_queue_count >= MANO_ERROR_QUEUE_CAPACITY) {
        return false;
    }

    if (state->error_queue_count == state->error_queue_capacity) {
        const size_t capacity = state->error_queue_capacity == 0U
                                    ? 4U
                                    : state->error_queue_capacity * 2U;

        mano_queued_error_t *grown =
            realloc(state->error_queue, capacity * sizeof(*grown));

        if (grown == NULL) {
            return false;
        }

        state->error_queue = grown;
        state->error_queue_capacity = capacity;
    }

    char *title_copy = copy_text(title, title_size);

    if (title_copy == NULL) {
        return false;
    }

    char *message_copy = copy_text(message, message_size);

    if (message_copy == NULL) {
        free(title_copy);
        return false;
    }

    mano_queued_error_t *entry =
        &state->error_queue[state->error_queue_count++];

    entry->title = title_copy;
    entry->message = message_copy;
    return true;
}

mano_error_admission_t mano_admit_error(bool visible, bool fading,
                                        size_t queued) {
    if (visible) {
        return MANO_ERROR_ADMISSION_DROP;
    }

    if (!fading) {
        return MANO_ERROR_ADMISSION_SHOW;
    }

    return queued < MANO_ERROR_QUEUE_CAPACITY ? MANO_ERROR_ADMISSION_QUEUE
                                              : MANO_ERROR_ADMISSION_DROP;
}

bool mano_error_dialog_idle(bool open, const mano_fade_t *error) {
    return !open && mano_fade_released(error);
}

bool mano_dialog_released(const mano_fade_t *value) {
    return mano_fade_released(value);
}

void mano_overlay_state_latch_busy_kind(mano_overlay_state_t *state, bool busy,
                                        bool exporting) {
    if (!busy) {
        state->busy_open = false;
        return;
    }

    if (state->busy_open) {
        return;
    }

    state->busy_open = true;
    state->busy_exporting = exporting;
}

bool mano_preview_black_blocking(const mano_preview_black_t *black) {
    return black->phase != MANO_PREVIEW_BLACK_PHASE_NONE;
}

void mano_script_state_destroy(mano_script_state_t *state) {
    free(state->stage_fade.background);
    free(state->line_text.data);
    free(state->video_export.path);
    free(state->video_export.progress_title);
    free(state->online_api.tts.key);
    free(state->online_api.mt.key);
    free(state->online_api.bots.key);
    free(state->online_api.voices.api_key);
    free(state->online_api.label_language);

    for (size_t index = 0U; index < state->stage_actors.count; ++index) {
        free(state->stage_actors.items[index].character_id);
    }

    free(state->stage_actors.items);
    mano_text_list_destroy(&state->preview_assets);
    mano_text_list_destroy(&state->music_options);
    mano_text_list_destroy(&state->scene_options);
    mano_text_list_destroy(&state->speaker_options);
    mano_text_list_destroy(&state->tone_options);
    mano_text_list_destroy(&state->actor_options.characters);
    mano_text_list_destroy(&state->actor_options.positions);
    mano_text_list_destroy(&state->actor_options.no_expressions);

    for (size_t index = 0U; index < state->actor_options.expression_count;
         ++index) {
        mano_text_list_destroy(&state->actor_options.expressions[index].labels);
    }

    free(state->actor_options.expressions);
    mano_text_list_destroy(&state->online_api.voices.ids);
    mano_text_list_destroy(&state->online_api.tts_provider_labels);
    mano_text_list_destroy(&state->online_api.mt_provider_labels);
    mano_text_list_destroy(&state->online_api.bots_provider_labels);

    for (size_t index = 0U; index < state->online_api.voices.jobs.count;
         ++index) {
        free(state->online_api.voices.jobs.items[index].api_key);
        free(state->online_api.voices.jobs.items[index].voice_id);
    }

    free(state->online_api.voices.jobs.items);
}

bool mano_script_state_selection(const mano_script_state_t *state,
                                 size_t *scene_index, size_t *line_index) {
    if (state == NULL || scene_index == NULL || line_index == NULL) {
        return false;
    }

    *scene_index = state->scene_index;
    *line_index = state->line_index;
    return true;
}

size_t mano_script_state_text_scene_value(const mano_script_state_t *state) {
    if (state->has_text_scene_value) {
        return state->text_scene_value;
    }

    return state->has_text_scene ? state->text_scene : state->scene_index;
}

size_t mano_script_state_text_line_value(const mano_script_state_t *state) {
    if (state->has_text_line_value) {
        return state->text_line_value;
    }

    return state->has_text_line ? state->text_line : state->line_index;
}

void mano_text_buffer_assign(mano_text_buffer_t *text, const char *value,
                             size_t size) {
    if (value == NULL) {
        size = 0U;
    }

    if (size + 1U > text->capacity) {
        char *grown = realloc(text->data, size + 1U);

        if (grown == NULL) {
            return;
        }

        text->data = grown;
        text->capacity = size + 1U;
    }

    if (text->data == NULL) {
        return;
    }

    memcpy(text->data, value, size);
    text->data[size] = '\0';
    text->size = size;
}

void mano_join_state_init(mano_join_state_t *state) {
    memset(state, 0, sizeof(*state));
    state->fade = (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 5.0F};

    state->add_modal =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    state->delete_modal =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 8.0F};
}

void mano_join_state_destroy(mano_join_state_t *state) {
    free(state->add_address.data);
    free(state->add_error);
    free(state->delete_text);
    memset(state, 0, sizeof(*state));
}

void mano_new_game_state_init(mano_new_game_state_t *state) {
    memset(state, 0, sizeof(*state));
    mano_online_api_state_init(&state->online);

    state->maps_fade =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 7.0F};

    state->role_list_modal =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    state->role_add_modal =
        (mano_fade_t){.current = 0.0F, .target = 0.0F, .speed = 8.0F};
}

void mano_new_game_state_destroy(mano_new_game_state_t *state) {
    free(state->room_text.data);
    free(state->password_text.data);
    free(state->capacity_text.data);
    free(state->port_text.data);
    mano_online_api_state_destroy(&state->online);
    memset(state, 0, sizeof(*state));
}
