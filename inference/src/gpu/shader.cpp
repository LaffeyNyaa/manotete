#include "manotete/inference/gpu/shader.h"

#include <cstddef>
#include <span>
#include <string_view>

#include "shaders_embedded.h"

namespace manotete::inference::gpu {
std::size_t shader_count() {
    return std::span<const shader>{shader_list}.size();
}

const shader *shader_at(std::size_t index) {
    const std::span<const shader> shaders{shader_list};

    if (index >= shaders.size()) {
        return nullptr;
    }

    return shaders.subspan(index, 1).data();
}

const shader *find_shader(std::string_view name) {
    for (const shader &entry : std::span<const shader>{shader_list}) {
        if (entry.name == name) {
            return &entry;
        }
    }

    return nullptr;
}
} // namespace manotete::inference::gpu
