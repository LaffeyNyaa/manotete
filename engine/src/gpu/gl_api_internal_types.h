#ifndef MANOTETE_ENGINE_GPU_GL_API_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_GPU_GL_API_INTERNAL_TYPES_H

#include <cstdint>
#include <string_view>

namespace manotete::engine::gpu::gl {
/// One shader stage to compile: its GL stage type, its source and the label
/// failures carry; bundled so a swapped pair of stages cannot compile.
struct shader_stage {
    std::uint32_t type;
    std::string_view source;
    std::string_view label;
};
} // namespace manotete::engine::gpu::gl

#endif // MANOTETE_ENGINE_GPU_GL_API_INTERNAL_TYPES_H
