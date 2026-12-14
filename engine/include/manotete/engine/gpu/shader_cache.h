#ifndef MANOTETE_ENGINE_GPU_SHADER_CACHE_H
#define MANOTETE_ENGINE_GPU_SHADER_CACHE_H

#include <string>

namespace manotete::engine::gpu {
/** The shader cache directory, created when missing; empty when unavailable. */
std::string shader_cache_directory();

/** Removes everything in the shader cache directory and recreates it. */
void clear_shader_cache_directory();
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_SHADER_CACHE_H
