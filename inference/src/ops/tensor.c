#include "manotete/inference/ops/tensor.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/inference/log_sink.h"

// A bump allocator that never grows. Every block is 16 byte aligned, so the
// shared GPU uploads and the CPU kernels that read the same layout agree on
// their offsets.
#define ARENA_ALIGNMENT 16U

struct mano_arena {
    unsigned char *data;
    size_t capacity;
    size_t used;
};

static void arena_report_overflow(size_t size, size_t used, size_t capacity) {
    mano_log_sink_record_values(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                                MANO_LOG_STAGE_ARENA_OVERFLOW, (int64_t)size,
                                (int64_t)used, (int64_t)capacity);
}

mano_arena_t *mano_arena_create(void) {
    return calloc(1U, sizeof(mano_arena_t));
}

mano_arena_t *mano_arena_create_over(unsigned char *data, size_t size) {
    mano_arena_t *arena = mano_arena_create();

    if (arena == NULL) {
        return NULL;
    }

    arena->data = data;
    arena->capacity = size;
    return arena;
}

void mano_arena_destroy(mano_arena_t *arena) {
    // The buffer stays with whoever handed it in, so only the handle dies.
    free(arena);
}

mano_status_t mano_arena_alloc(mano_arena_t *arena, size_t size, void **out) {
    if (arena == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (arena->data == NULL) {
        arena_report_overflow(size, arena->used, arena->capacity);
        return MANO_ERR_ALLOC;
    }

    const size_t used = (arena->used + (ARENA_ALIGNMENT - 1U)) &
                        ~((size_t)(ARENA_ALIGNMENT - 1U));

    if (used > arena->capacity || size > arena->capacity - used) {
        arena_report_overflow(size, used, arena->capacity);
        return MANO_ERR_ALLOC;
    }

    arena->used = used + size;
    *out = (void *)(arena->data + used);
    return MANO_OK;
}

void mano_arena_reset(mano_arena_t *arena) {
    if (arena == NULL) {
        return;
    }

    arena->used = 0U;
}

void mano_arena_rewind(mano_arena_t *arena, size_t used) {
    if (arena == NULL) {
        return;
    }

    arena->used = used;
}

size_t mano_arena_capacity(const mano_arena_t *arena) {
    return arena == NULL ? 0U : arena->capacity;
}

size_t mano_arena_used(const mano_arena_t *arena) {
    return arena == NULL ? 0U : arena->used;
}
