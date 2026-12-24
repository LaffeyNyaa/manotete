#ifndef MANOTETE_ENGINE_GPU_BACKEND_CAPABILITIES_H
#define MANOTETE_ENGINE_GPU_BACKEND_CAPABILITIES_H

namespace manotete::engine::gpu {
/// What the initialized backend reports to the renderer: its texture size
/// ceiling and whether the shader cache still needs a warm-up pass.
struct backend_capabilities {
    bool created = false;
    int max_texture_size = 0;
    bool shader_cache_pending = false;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_BACKEND_CAPABILITIES_H
