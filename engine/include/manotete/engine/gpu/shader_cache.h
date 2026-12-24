#ifndef MANOTETE_ENGINE_GPU_SHADER_CACHE_H
#define MANOTETE_ENGINE_GPU_SHADER_CACHE_H

#include <string>

namespace manotete::engine::gpu {
class shader_cache {
  public:
    /// @return Cache directory path, or an empty string when no writable
    /// directory is available.
    static std::string shader_cache_directory();

    /// Removes everything in the shader cache directory and recreates it.
    static void clear_shader_cache_directory();
};

inline constexpr auto shader_cache_directory =
    &shader_cache::shader_cache_directory;

inline constexpr auto clear_shader_cache_directory =
    &shader_cache::clear_shader_cache_directory;
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_SHADER_CACHE_H
