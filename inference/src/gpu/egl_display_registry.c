#include "manotete/inference/gpu/egl_display_registry.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include <EGL/egl.h>

typedef struct {
    EGLDisplay display;
    int users;
} egl_display_user_t;

struct mano_infer_egl_display_registry {
    mtx_t mutex;
    egl_display_user_t *entries;
    size_t count;
    size_t capacity;
};

typedef struct {
    once_flag once;
    struct mano_infer_egl_display_registry *registry;
} egl_registry_holder_t;

static egl_registry_holder_t *egl_registry_holder(void) {
    static egl_registry_holder_t holder = {ONCE_FLAG_INIT, NULL};
    return &holder;
}

static void init_registry(void) {
    egl_registry_holder_t *holder = egl_registry_holder();
    struct mano_infer_egl_display_registry *registry =
        calloc(1U, sizeof(*registry));

    if (registry != NULL &&
        mtx_init(&registry->mutex, mtx_plain) != thrd_success) {
        free(registry);
        registry = NULL;
    }

    holder->registry = registry;
}

mano_infer_egl_display_registry_t *
mano_infer_egl_display_registry_instance(void) {
    egl_registry_holder_t *holder = egl_registry_holder();
    call_once(&holder->once, init_registry);
    return holder->registry;
}

mano_status_t mano_infer_egl_display_registry_acquire(
    mano_infer_egl_display_registry_t *registry, EGLDisplay display) {
    if (registry == NULL || display == EGL_NO_DISPLAY) {
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&registry->mutex);

    for (size_t i = 0U; i < registry->count; ++i) {
        if (registry->entries[i].display == display) {
            ++registry->entries[i].users;
            (void)mtx_unlock(&registry->mutex);
            return MANO_OK;
        }
    }

    if (eglInitialize(display, NULL, NULL) == EGL_FALSE) {
        (void)mtx_unlock(&registry->mutex);
        return MANO_ERR_STATE;
    }

    mano_status_t status = MANO_OK;

    if (registry->count == registry->capacity) {
        const size_t next =
            registry->capacity == 0U ? 4U : registry->capacity * 2U;

        egl_display_user_t *grown =
            realloc(registry->entries, next * sizeof(*grown));

        if (grown == NULL) {
            (void)eglTerminate(display);
            status = MANO_ERR_ALLOC;
        } else {
            registry->entries = grown;
            registry->capacity = next;
        }
    }

    if (status == MANO_OK) {
        registry->entries[registry->count].display = display;
        registry->entries[registry->count].users = 1;
        ++registry->count;
    }

    (void)mtx_unlock(&registry->mutex);
    return status;
}

void mano_infer_egl_display_registry_release(
    mano_infer_egl_display_registry_t *registry, EGLDisplay display) {
    if (registry == NULL || display == EGL_NO_DISPLAY) {
        return;
    }

    (void)mtx_lock(&registry->mutex);

    for (size_t i = 0U; i < registry->count; ++i) {
        if (registry->entries[i].display != display) {
            continue;
        }

        if (--registry->entries[i].users != 0) {
            break;
        }

        memmove(registry->entries + i, registry->entries + i + 1U,
                (registry->count - i - 1U) * sizeof(*registry->entries));

        --registry->count;
        (void)eglTerminate(display);
        break;
    }

    (void)mtx_unlock(&registry->mutex);
}
