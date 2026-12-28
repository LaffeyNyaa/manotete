#ifndef MANOTETE_ENGINE_GPU_GL_FUNCTION_LOADER_H
#define MANOTETE_ENGINE_GPU_GL_FUNCTION_LOADER_H

#include <memory>

#include "manotete/engine/gpu/gl_api.h"

namespace manotete::engine::gpu::gl {
/// Resolves every OpenGL entry point the renderer needs into one functions
/// table for the current context.
class gl_function_loader {
  public:
    explicit gl_function_loader(functions &api);

    ~gl_function_loader();
    gl_function_loader(const gl_function_loader &) = delete;
    gl_function_loader &operator=(const gl_function_loader &) = delete;
    gl_function_loader(gl_function_loader &&) = delete;
    gl_function_loader &operator=(gl_function_loader &&) = delete;

    /// @return False when at least one GL entry point is missing.
    bool load();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::gpu::gl

#endif // MANOTETE_ENGINE_GPU_GL_FUNCTION_LOADER_H
