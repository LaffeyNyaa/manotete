#include "manotete/engine/gpu/renderer_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/renderer_state_types.h"
#include "manotete/engine/gpu/renderer_types.h"

#define RENDERER_STATE_INITIAL_TEXTURES 8U

// The texture table: a plain growable block of slots owned by the state.
typedef struct mano_renderer_texture_table {
    mano_texture_slot_t *items;
    size_t count;
    size_t capacity;
} mano_renderer_texture_table_t;

struct mano_renderer_state {
    int max_texture_size;
    mano_renderer_texture_table_t textures;
    mano_texture_id_t next_texture_id;
    bool shader_cache_pending;
    uint32_t warmup_step;
};

static size_t find_index(const mano_renderer_state_t *state,
                         mano_texture_id_t id) {
    if (state == NULL || id == MANO_TEXTURE_NONE) {
        return SIZE_MAX;
    }

    for (size_t index = 0U; index < state->textures.count; ++index) {
        if (state->textures.items[index].id == id) {
            return index;
        }
    }

    return SIZE_MAX;
}

static mano_status_t table_push(mano_renderer_texture_table_t *table,
                                const mano_texture_slot_t *entry) {
    if (table->count == table->capacity) {
        size_t capacity = table->capacity == 0U
                              ? RENDERER_STATE_INITIAL_TEXTURES
                              : table->capacity * 2U;

        if (capacity < table->capacity ||
            capacity > SIZE_MAX / sizeof(mano_texture_slot_t)) {
            return MANO_ERR_ALLOC;
        }

        mano_texture_slot_t *items = (mano_texture_slot_t *)realloc(
            table->items, capacity * sizeof(mano_texture_slot_t));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        table->items = items;
        table->capacity = capacity;
    }

    table->items[table->count] = *entry;
    ++table->count;
    return MANO_OK;
}

mano_renderer_state_t *mano_renderer_state_create(void) {
    mano_renderer_state_t *state = calloc(1U, sizeof(mano_renderer_state_t));

    if (state == NULL) {
        return NULL;
    }

    state->max_texture_size = 0;
    state->next_texture_id = 1U;
    state->shader_cache_pending = false;
    state->warmup_step = 0U;
    return state;
}

void mano_renderer_state_destroy(mano_renderer_state_t *state) {
    if (state == NULL) {
        return;
    }

    free(state->textures.items);
    free(state);
}

void mano_renderer_state_apply_capabilities(
    mano_renderer_state_t *state,
    const mano_backend_capabilities_t *capabilities) {
    if (state == NULL || capabilities == NULL) {
        return;
    }

    state->max_texture_size = capabilities->max_texture_size;
    state->shader_cache_pending = capabilities->shader_cache_pending;
    state->warmup_step = 0U;
    state->next_texture_id = 1U;
    state->textures.count = 0U;
}

const mano_texture_slot_t *
mano_renderer_state_find_texture(const mano_renderer_state_t *state,
                                 mano_texture_id_t id) {
    const size_t index = find_index(state, id);

    if (index == SIZE_MAX) {
        return NULL;
    }

    return &state->textures.items[index];
}

mano_status_t mano_renderer_state_add_texture(mano_renderer_state_t *state,
                                              const mano_texture_slot_t *slot,
                                              mano_texture_id_t *out) {
    if (state == NULL || slot == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_texture_slot_t entry = *slot;
    entry.id = state->next_texture_id;

    const mano_status_t status = table_push(&state->textures, &entry);

    if (status != MANO_OK) {
        return status;
    }

    // Growing may move the storage, so the id is the only thing handed back;
    // the caller never receives a pointer into the table.
    ++state->next_texture_id;
    *out = entry.id;
    return MANO_OK;
}

uintptr_t mano_renderer_state_remove_texture(mano_renderer_state_t *state,
                                             mano_texture_id_t id) {
    const size_t index = find_index(state, id);

    if (index == SIZE_MAX) {
        return 0U;
    }

    mano_texture_slot_t *slot = &state->textures.items[index];
    const uintptr_t handle = slot->handle;
    const size_t last = state->textures.count - 1U;

    // The last slot moves into the hole, so the table keeps no tombstones.
    if (index != last) {
        *slot = state->textures.items[last];
    }

    --state->textures.count;
    return handle;
}

mano_pixel_size_t
mano_renderer_state_texture_size(const mano_renderer_state_t *state,
                                 mano_texture_id_t id) {
    const mano_texture_slot_t *slot =
        mano_renderer_state_find_texture(state, id);

    if (slot == NULL) {
        const mano_pixel_size_t zero = {.width = 0, .height = 0};
        return zero;
    }

    const mano_pixel_size_t size = {.width = slot->width,
                                    .height = slot->height};

    return size;
}

size_t mano_renderer_state_texture_count(const mano_renderer_state_t *state) {
    if (state == NULL) {
        return 0U;
    }

    return state->textures.count;
}

const mano_texture_slot_t *
mano_renderer_state_texture_at(const mano_renderer_state_t *state,
                               size_t index) {
    if (state == NULL || index >= state->textures.count) {
        return NULL;
    }

    return &state->textures.items[index];
}

int mano_renderer_state_max_texture_size(const mano_renderer_state_t *state) {
    return state == NULL ? 0 : state->max_texture_size;
}

bool mano_renderer_state_advance_warmup(mano_renderer_state_t *state,
                                        uint32_t total) {
    if (state == NULL) {
        return false;
    }

    if (state->warmup_step >= total) {
        state->shader_cache_pending = false;
        return false;
    }

    ++state->warmup_step;
    return true;
}

uint32_t mano_renderer_state_warmup_step(const mano_renderer_state_t *state) {
    return state == NULL ? 0U : state->warmup_step;
}

bool mano_renderer_state_shader_cache_pending(
    const mano_renderer_state_t *state) {
    return state != NULL && state->shader_cache_pending;
}
