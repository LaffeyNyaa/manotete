#include "manotete/inference/gpu/egl_display_registry.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include <EGL/egl.h>

struct egl_display_user {
    EGLDisplay display;
    int users;
};

struct mano_infer_egl_display_registry {
    mtx_t mutex;
    struct egl_display_user *entries;
    size_t count;
    size_t capacity;
};

struct egl_registry_holder {
    once_flag once;
    struct mano_infer_egl_display_registry *registry;
};

static struct egl_registry_holder *egl_registry_holder(void) {
    static struct egl_registry_holder holder = {ONCE_FLAG_INIT, NULL};
    return &holder;
}

static void init_registry(void) {
    struct egl_registry_holder *holder = egl_registry_holder();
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
    struct egl_registry_holder *holder = egl_registry_holder();
    call_once(&holder->once, init_registry);
    return holder->registry;
}

bool mano_infer_egl_display_registry_acquire(
    mano_infer_egl_display_registry_t *registry, EGLDisplay display) {
    if (registry == NULL || display == EGL_NO_DISPLAY) {
        return false;
    }

    (void)mtx_lock(&registry->mutex);

    for (size_t i = 0U; i < registry->count; ++i) {
        if (registry->entries[i].display == display) {
            ++registry->entries[i].users;
            (void)mtx_unlock(&registry->mutex);
            return true;
        }
    }

    if (eglInitialize(display, NULL, NULL) == EGL_FALSE) {
        (void)mtx_unlock(&registry->mutex);
        return false;
    }

    bool ok = true;

    if (registry->count == registry->capacity) {
        const size_t next =
            registry->capacity == 0U ? 4U : registry->capacity * 2U;

        struct egl_display_user *grown =
            realloc(registry->entries, next * sizeof(*grown));

        if (grown == NULL) {
            (void)eglTerminate(display);
            ok = false;
        } else {
            registry->entries = grown;
            registry->capacity = next;
        }
    }

    if (ok) {
        registry->entries[registry->count].display = display;
        registry->entries[registry->count].users = 1;
        ++registry->count;
    }

    (void)mtx_unlock(&registry->mutex);
    return ok;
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
