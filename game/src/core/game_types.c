#include "manotete/game/core/game_types.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/text_list.h"

static char *dup_text(const char *text, size_t size) {
    char *copy;

    if (size == 0U) {
        return NULL;
    }

    copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';
    return copy;
}

void mano_map_floor_memory_destroy(mano_map_floor_memory_t *memory) {
    size_t index;

    if (memory == NULL) {
        return;
    }

    for (index = 0U; index < memory->count; ++index) {
        free(memory->items[index].map_id);
    }

    free(memory->items);
    memory->items = NULL;
    memory->count = 0U;
    memory->capacity = 0U;
}

bool mano_map_floor_memory_get(const mano_map_floor_memory_t *memory,
                               const char *map_id, float *out_y) {
    size_t index;

    if (memory == NULL || map_id == NULL || out_y == NULL) {
        return false;
    }

    for (index = 0U; index < memory->count; ++index) {
        if (strcmp(memory->items[index].map_id, map_id) == 0) {
            *out_y = memory->items[index].floor_y;
            return true;
        }
    }

    return false;
}

bool mano_map_floor_memory_set(mano_map_floor_memory_t *memory,
                               const char *map_id, float y) {
    char *copy;
    size_t index;
    size_t capacity;
    mano_map_floor_memory_entry_t *items;

    if (memory == NULL || map_id == NULL || map_id[0] == '\0') {
        return false;
    }

    for (index = 0U; index < memory->count; ++index) {
        if (strcmp(memory->items[index].map_id, map_id) == 0) {
            memory->items[index].floor_y = y;
            return true;
        }
    }

    copy = dup_text(map_id, strlen(map_id));

    if (copy == NULL) {
        return false;
    }

    if (memory->count == memory->capacity) {
        capacity = memory->capacity == 0U ? 8U : memory->capacity * 2U;
        items = realloc(memory->items, capacity * sizeof(*memory->items));

        if (items == NULL) {
            free(copy);
            return false;
        }

        memory->items = items;
        memory->capacity = capacity;
    }

    memory->items[memory->count].map_id = copy;
    memory->items[memory->count].floor_y = y;
    ++memory->count;
    return true;
}

void mano_character_editor_state_init(mano_character_editor_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));
    mano_text_list_init(&state->terms_snapshot);
    mano_text_list_init(&state->presets_snapshot);
    mano_text_list_init(&state->presets_created_voices);
}

void mano_character_editor_state_destroy(mano_character_editor_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_text_list_destroy(&state->terms_snapshot);
    mano_text_list_destroy(&state->presets_snapshot);
    mano_text_list_destroy(&state->presets_created_voices);
    memset(state, 0, sizeof(*state));
}

void mano_map_editor_state_init(mano_map_editor_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));
    state->zoom = 1.0F;
    state->zoom_shown = 1.0F;
    state->zoom_anchor_x = 0.5F;
    state->zoom_anchor_y = 0.5F;
}

void mano_map_editor_state_destroy(mano_map_editor_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_map_floor_memory_destroy(&state->floor_memory);
    memset(state, 0, sizeof(*state));
}

void mano_script_editor_state_init(mano_script_editor_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));
}
