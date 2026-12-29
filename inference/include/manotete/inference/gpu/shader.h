#ifndef MANO_INFERENCE_GPU_SHADER_H
#define MANO_INFERENCE_GPU_SHADER_H

#include <stddef.h>
#include <stdint.h>

/// One embedded compute shader: `name` is the source file stem, `data` and
/// `size` its platform payload. The name and the bytes are borrowed from the
/// static table the embedding step generated, so they live for the process.
typedef struct mano_gpu_shader {
    const char *name;
    size_t name_size;
    const void *data;
    uint32_t size;
} mano_gpu_shader_t;

/// @return How many shaders the module embedded.
size_t mano_shader_count(void);

/// @return The embedded shader at `index`, or NULL past the end.
const mano_gpu_shader_t *mano_shader_at(size_t index);

/// Looks a shader up by its source file stem.
/// @return The shader, or NULL when no embedded payload bears that name.
const mano_gpu_shader_t *mano_shader_find(const char *name, size_t name_size);

#endif // MANO_INFERENCE_GPU_SHADER_H
