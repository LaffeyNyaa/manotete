#include "manotete/inference/gpu/shader.h"

#include <stddef.h>
#include <string.h>

#include "inference/shaders_embedded.h"

size_t mano_shader_count(void) {
    return sizeof(shader_list) / sizeof(shader_list[0]);
}

const mano_gpu_shader_t *mano_shader_at(size_t index) {
    if (index >= mano_shader_count()) {
        return NULL;
    }

    return &shader_list[index];
}

const mano_gpu_shader_t *mano_shader_find(const char *name, size_t name_size) {
    if (name == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < mano_shader_count(); ++i) {
        const mano_gpu_shader_t *entry = &shader_list[i];

        if (entry->name_size == name_size &&
            memcmp(entry->name, name, name_size) == 0) {
            return entry;
        }
    }

    return NULL;
}
