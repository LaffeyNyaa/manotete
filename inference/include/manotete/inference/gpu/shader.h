#ifndef MANOTETE_INFERENCE_GPU_SHADER_H
#define MANOTETE_INFERENCE_GPU_SHADER_H

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace manotete::inference::gpu {
/** One embedded compute shader: name is the file stem, data and size its
    platform payload. */
struct shader {
    std::string_view name;
    const void *data;
    std::uint32_t size;
};

std::size_t shader_count();

/** Embedded shader at index, or nullptr past the end. */
const shader *shader_at(std::size_t index);

/** Returns the embedded shader registered under name, or nullptr. */
const shader *find_shader(std::string_view name);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_SHADER_H
