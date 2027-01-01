#include "manotete/engine/ui/text_prebaker.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_rasterizer.h"

typedef struct {
    mano_font_face_t face;
    uint32_t codepoint;
} mano_prebaker_request_t;

struct mano_text_prebaker {
    const mano_font_set_t *fonts;
    mtx_t lock;
    cnd_t wake;
    thrd_t *workers;
    int worker_count;
    bool lock_ready;
    bool wake_ready;

    mano_prebaker_request_t *requests;
    size_t request_head;
    size_t request_count;
    size_t request_capacity;

    mano_baked_glyph_t *results;
    size_t result_head;
    size_t result_count;
    size_t result_capacity;

    uint64_t *queued;
    size_t queued_count;
    size_t queued_capacity;
    bool stopping;
};

static size_t queued_lower_bound(const mano_text_prebaker_t *prebaker,
                                 uint64_t key) {
    size_t low = 0U;
    size_t high = prebaker->queued_count;

    while (low < high) {
        const size_t middle = low + ((high - low) / 2U);

        if (prebaker->queued[middle] < key) {
            low = middle + 1U;
        } else {
            high = middle;
        }
    }

    return low;
}

static mano_status_t queued_insert(mano_text_prebaker_t *prebaker,
                                   uint64_t key) {
    const size_t at = queued_lower_bound(prebaker, key);

    if (at < prebaker->queued_count && prebaker->queued[at] == key) {
        return MANO_OK;
    }

    if (prebaker->queued_count >= prebaker->queued_capacity) {
        const size_t grown = prebaker->queued_capacity == 0U
                                 ? 64U
                                 : prebaker->queued_capacity * 2U;

        uint64_t *block =
            (uint64_t *)realloc(prebaker->queued, grown * sizeof(uint64_t));

        if (block == NULL) {
            return MANO_ERR_ALLOC;
        }

        prebaker->queued = block;
        prebaker->queued_capacity = grown;
    }

    if (at < prebaker->queued_count) {
        memmove(prebaker->queued + at + 1U, prebaker->queued + at,
                (prebaker->queued_count - at) * sizeof(uint64_t));
    }

    prebaker->queued[at] = key;
    prebaker->queued_count += 1U;

    return MANO_OK;
}

static void queued_remove(mano_text_prebaker_t *prebaker, uint64_t key) {
    const size_t at = queued_lower_bound(prebaker, key);

    if (at < prebaker->queued_count && prebaker->queued[at] == key) {
        memmove(prebaker->queued + at, prebaker->queued + at + 1U,
                (prebaker->queued_count - at - 1U) * sizeof(uint64_t));

        prebaker->queued_count -= 1U;
    }
}

static bool push_request(mano_text_prebaker_t *prebaker,
                         mano_prebaker_request_t request) {
    if (prebaker->request_count >= prebaker->request_capacity) {
        const size_t grown = prebaker->request_capacity == 0U
                                 ? 64U
                                 : prebaker->request_capacity * 2U;

        mano_prebaker_request_t *block = (mano_prebaker_request_t *)malloc(
            grown * sizeof(mano_prebaker_request_t));

        if (block == NULL) {
            return false;
        }

        for (size_t index = 0U; index < prebaker->request_count; ++index) {
            block[index] = prebaker->requests[(prebaker->request_head + index) %
                                              prebaker->request_capacity];
        }

        free(prebaker->requests);
        prebaker->requests = block;
        prebaker->request_head = 0U;
        prebaker->request_capacity = grown;
    }

    const size_t tail = (prebaker->request_head + prebaker->request_count) %
                        prebaker->request_capacity;

    prebaker->requests[tail] = request;
    prebaker->request_count += 1U;

    return true;
}

static bool push_result(mano_text_prebaker_t *prebaker,
                        const mano_baked_glyph_t *baked) {
    if (prebaker->result_count >= prebaker->result_capacity) {
        const size_t grown = prebaker->result_capacity == 0U
                                 ? 64U
                                 : prebaker->result_capacity * 2U;

        mano_baked_glyph_t *block =
            (mano_baked_glyph_t *)malloc(grown * sizeof(mano_baked_glyph_t));

        if (block == NULL) {
            return false;
        }

        for (size_t index = 0U; index < prebaker->result_count; ++index) {
            block[index] = prebaker->results[(prebaker->result_head + index) %
                                             prebaker->result_capacity];
        }

        free(prebaker->results);
        prebaker->results = block;
        prebaker->result_head = 0U;
        prebaker->result_capacity = grown;
    }

    const size_t tail = (prebaker->result_head + prebaker->result_count) %
                        prebaker->result_capacity;

    prebaker->results[tail] = *baked;
    prebaker->result_count += 1U;

    return true;
}

static int prebaker_worker(void *data) {
    mano_text_prebaker_t *prebaker = (mano_text_prebaker_t *)data;
    mano_text_rasterizer_t *rasterizer = NULL;

    if (mano_text_rasterizer_create(prebaker->fonts, &rasterizer) != MANO_OK) {
        rasterizer = NULL;
    }

    for (;;) {
        (void)mtx_lock(&prebaker->lock);

        while (!prebaker->stopping && prebaker->request_count == 0U) {
            (void)cnd_wait(&prebaker->wake, &prebaker->lock);
        }

        if (prebaker->stopping) {
            (void)mtx_unlock(&prebaker->lock);
            break;
        }

        const mano_prebaker_request_t request =
            prebaker->requests[prebaker->request_head];

        prebaker->request_head =
            (prebaker->request_head + 1U) % prebaker->request_capacity;

        prebaker->request_count -= 1U;

        (void)mtx_unlock(&prebaker->lock);

        mano_baked_glyph_t baked;
        mano_baked_glyph_init(&baked);
        baked.face = request.face;
        baked.codepoint = request.codepoint;
        baked.advance = 0.5F;

        if (rasterizer != NULL) {
            (void)mano_text_rasterizer_bake(rasterizer, request.face,
                                            request.codepoint, &baked);
        }

        (void)mtx_lock(&prebaker->lock);

        queued_remove(prebaker,
                      mano_glyph_key(request.face, request.codepoint));

        if (!push_result(prebaker, &baked)) {
            mano_baked_glyph_release(&baked);
        }

        (void)mtx_unlock(&prebaker->lock);
    }

    mano_text_rasterizer_destroy(rasterizer);
    return 0;
}

mano_text_prebaker_t *mano_text_prebaker_create(int worker_count,
                                                const mano_font_set_t *fonts) {
    if (fonts == NULL) {
        return NULL;
    }

    mano_text_prebaker_t *prebaker =
        (mano_text_prebaker_t *)calloc(1U, sizeof(mano_text_prebaker_t));

    if (prebaker == NULL) {
        return NULL;
    }

    prebaker->fonts = fonts;

    if (mtx_init(&prebaker->lock, mtx_plain) != thrd_success) {
        mano_text_prebaker_destroy(prebaker);
        return NULL;
    }

    prebaker->lock_ready = true;

    if (cnd_init(&prebaker->wake) != thrd_success) {
        mano_text_prebaker_destroy(prebaker);
        return NULL;
    }

    prebaker->wake_ready = true;

    const int count = worker_count < 1 ? 1 : worker_count;

    prebaker->workers = (thrd_t *)calloc((size_t)count, sizeof(thrd_t));

    if (prebaker->workers == NULL) {
        mano_text_prebaker_destroy(prebaker);
        return NULL;
    }

    for (int index = 0; index < count; ++index) {
        if (thrd_create(&prebaker->workers[prebaker->worker_count],
                        prebaker_worker, prebaker) != thrd_success) {
            mano_text_prebaker_destroy(prebaker);
            return NULL;
        }

        prebaker->worker_count += 1;
    }

    return prebaker;
}

void mano_text_prebaker_destroy(mano_text_prebaker_t *prebaker) {
    if (prebaker == NULL) {
        return;
    }

    if (prebaker->lock_ready && prebaker->wake_ready) {
        (void)mtx_lock(&prebaker->lock);
        prebaker->stopping = true;
        (void)cnd_broadcast(&prebaker->wake);
        (void)mtx_unlock(&prebaker->lock);
    }

    for (int index = 0; index < prebaker->worker_count; ++index) {
        (void)thrd_join(prebaker->workers[index], NULL);
    }

    for (size_t index = 0U; index < prebaker->result_count; ++index) {
        const size_t at =
            (prebaker->result_head + index) % prebaker->result_capacity;

        mano_baked_glyph_release(&prebaker->results[at]);
    }

    if (prebaker->wake_ready) {
        (void)cnd_destroy(&prebaker->wake);
    }

    if (prebaker->lock_ready) {
        (void)mtx_destroy(&prebaker->lock);
    }

    free(prebaker->workers);
    free(prebaker->requests);
    free(prebaker->results);
    free(prebaker->queued);
    free(prebaker);
}

void mano_text_prebaker_request(mano_text_prebaker_t *prebaker,
                                mano_font_face_t face, uint32_t codepoint) {
    if (prebaker == NULL || !prebaker->lock_ready) {
        return;
    }

    (void)mtx_lock(&prebaker->lock);

    if (queued_insert(prebaker, mano_glyph_key(face, codepoint)) == MANO_OK) {
        const mano_prebaker_request_t request = {face, codepoint};

        if (!push_request(prebaker, request)) {
            queued_remove(prebaker, mano_glyph_key(face, codepoint));
        } else {
            (void)cnd_signal(&prebaker->wake);
        }
    }

    (void)mtx_unlock(&prebaker->lock);
}

bool mano_text_prebaker_take(mano_text_prebaker_t *prebaker,
                             mano_baked_glyph_t *out) {
    if (prebaker == NULL || out == NULL || !prebaker->lock_ready) {
        return false;
    }

    (void)mtx_lock(&prebaker->lock);

    bool taken = false;

    if (prebaker->result_count != 0U) {
        *out = prebaker->results[prebaker->result_head];
        mano_baked_glyph_init(&prebaker->results[prebaker->result_head]);

        prebaker->result_head =
            (prebaker->result_head + 1U) % prebaker->result_capacity;

        prebaker->result_count -= 1U;
        taken = true;
    }

    (void)mtx_unlock(&prebaker->lock);
    return taken;
}
