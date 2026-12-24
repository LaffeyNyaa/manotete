#ifndef MANOTETE_ENGINE_GPU_GL_PROGRAM_CACHE_H
#define MANOTETE_ENGINE_GPU_GL_PROGRAM_CACHE_H

#include <cstdint>
#include <memory>
#include <string>

#include "manotete/engine/gpu/gl_api.h"

namespace manotete::engine::gpu {
/// The on-disk cache of the linked UI program: a driver program binary plus the
/// identity it was built for, so a relaunch skips shader compilation. The cache
/// is keyed on the shader sources and the GL strings, so a driver or shader
/// change invalidates it.
class gl_program_cache final {
  public:
    /// Keeps the cache under `directory`; an empty directory disables it.
    /// @throws std::bad_alloc when a container or string grows.
    explicit gl_program_cache(std::string directory);

    ~gl_program_cache();
    gl_program_cache(const gl_program_cache &) = delete;
    gl_program_cache &operator=(const gl_program_cache &) = delete;
    gl_program_cache(gl_program_cache &&) = delete;
    gl_program_cache &operator=(gl_program_cache &&) = delete;

    /// @return Cached program handle, or 0 when none is usable.
    /// @throws std::bad_alloc when a container or string grows.
    std::uint32_t load(gl::functions &api);

    /// Stores `program`'s binary when the driver exports one.
    /// @throws std::bad_alloc when a container or string grows.
    void store(gl::functions &api, std::uint32_t program);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_GL_PROGRAM_CACHE_H
