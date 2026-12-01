#pragma once

#include <string>

namespace mano::engine::gpu {

/** The shader cache directory, created when missing; empty when unavailable. */
std::string shader_cache_directory();

/** Removes everything in the shader cache directory and recreates it. */
void clear_shader_cache_directory();

} // namespace mano::engine::gpu
