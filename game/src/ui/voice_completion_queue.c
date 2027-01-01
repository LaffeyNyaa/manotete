#include "manotete/game/ui/voice_completion_queue.h"

#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/status.h"

struct mano_voice_completion_queue {
    mtx_t mutex;
    mano_voice_completion_list_t completions;
};

void mano_voice_completion_destroy(mano_voice_completion_t *completion) {
    if (completion == NULL) {
        return;
    }

    free(completion->screen);

    for (size_t i = 0U; i < completion->voice_ids.count; ++i) {
        free(completion->voice_ids.items[i]);
    }

    free(completion->voice_ids.items);
    memset(completion, 0, sizeof(*completion));
}

void mano_voice_completion_list_destroy(mano_voice_completion_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0U; i < list->count; ++i) {
        mano_voice_completion_destroy(&list->items[i]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_voice_completion_queue_t *mano_voice_completion_queue_instance(void) {
    static mano_voice_completion_queue_t *queue = NULL;

    if (queue == NULL) {
        queue = calloc(1U, sizeof(*queue));

        if (queue == NULL) {
            return NULL;
        }

        if (mtx_init(&queue->mutex, mtx_plain) != thrd_success) {
            free(queue);
            queue = NULL;
            return NULL;
        }
    }

    return queue;
}

mano_status_t
mano_voice_completion_queue_post(mano_voice_completion_queue_t *queue,
                                 mano_voice_completion_t completion) {
    if (queue == NULL) {
        mano_voice_completion_destroy(&completion);
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&queue->mutex);

    mano_voice_completion_list_t *list = &queue->completions;

    if (list->count == list->capacity) {
        const size_t next = list->capacity == 0U ? 8U : list->capacity * 2U;

        mano_voice_completion_t *grown =
            realloc(list->items, next * sizeof(*grown));

        if (grown == NULL) {
            (void)mtx_unlock(&queue->mutex);
            mano_voice_completion_destroy(&completion);
            return MANO_ERR_ALLOC;
        }

        list->items = grown;
        list->capacity = next;
    }

    list->items[list->count++] = completion;
    (void)mtx_unlock(&queue->mutex);
    return MANO_OK;
}

mano_voice_completion_list_t
mano_voice_completion_queue_take(mano_voice_completion_queue_t *queue,
                                 const char *screen, size_t screen_size) {
    mano_voice_completion_list_t taken = {0};

    if (queue == NULL) {
        return taken;
    }

    (void)mtx_lock(&queue->mutex);

    for (size_t index = 0U; index < queue->completions.count;) {
        const char *stored = queue->completions.items[index].screen;
        const size_t stored_size = stored == NULL ? 0U : strlen(stored);

        const bool matches =
            (screen == NULL || screen_size == 0U)
                ? (stored == NULL || stored_size == 0U)
                : (stored != NULL && stored_size == screen_size &&
                   memcmp(stored, screen, screen_size) == 0);

        if (!matches) {
            ++index;
            continue;
        }

        if (taken.count == taken.capacity) {
            const size_t next = taken.capacity == 0U ? 8U : taken.capacity * 2U;

            mano_voice_completion_t *grown =
                realloc(taken.items, next * sizeof(*grown));

            if (grown == NULL) {
                break;
            }

            taken.items = grown;
            taken.capacity = next;
        }

        taken.items[taken.count++] = queue->completions.items[index];

        for (size_t tail = index + 1U; tail < queue->completions.count;
             ++tail) {
            queue->completions.items[tail - 1U] =
                queue->completions.items[tail];
        }

        --queue->completions.count;
    }

    (void)mtx_unlock(&queue->mutex);
    return taken;
}
