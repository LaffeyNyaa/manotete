#pragma once

#include <cstdint>
#include <string_view>

namespace mano::inference::gpu {

/**
 * One embedded compute shader. name is the shader file stem, data points to
 * the platform payload and size counts its bytes.
 */
struct shader {
    std::string_view name;
    const void *data;
    std::uint32_t size;
};

/** Returns the embedded shader registered under name, or nullptr. */
const shader *find_shader(std::string_view name);

} // namespace mano::inference::gpu
