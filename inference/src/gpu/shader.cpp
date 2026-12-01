#include "mano/inference/gpu/shader.h"

#include <cstddef>

#include "mano/inference/gpu/backend.h"
#include "shaders_embedded.h"

namespace mano::inference::gpu {

std::size_t shader_count() {
    return sizeof(shader_list) / sizeof(shader_list[0]);
}

const shader *shader_at(std::size_t index) {
    if (index >= shader_count()) {
        return nullptr;
    }

    return &shader_list[index];
}

const shader *find_shader(std::string_view name) {
    const std::size_t count = shader_count();

    for (std::size_t i = 0; i < count; ++i) {
        if (shader_list[i].name == name) {
            return &shader_list[i];
        }
    }

    return nullptr;
}

} // namespace mano::inference::gpu
