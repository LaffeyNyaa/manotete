#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>

#include "manotete/inference/gpu/backend_gl_state.h"

namespace manotete::inference::gpu {
namespace {
GLuint program_name(void *kernel) {
    return static_cast<GLuint>(std::bit_cast<std::uintptr_t>(kernel));
}

void *kernel_handle(GLuint program) {
    return std::bit_cast<void *>(static_cast<std::uintptr_t>(program));
}
} // namespace

bool gl_kernel_compile(backend_state *state, const void *code, std::size_t size,
                       void **out_kernel) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();

    if (!gl_ensure_current(gl) || code == nullptr || out_kernel == nullptr) {
        return false;
    }

    GLuint shader = api.create_shader(gl_compute_shader);
    const GLchar *source = static_cast<const GLchar *>(code);
    const GLint length = static_cast<GLint>(size);
    api.shader_source(shader, 1, &source, &length);
    api.compile_shader(shader);

    GLint status = 0;
    api.get_shaderiv(shader, gl_compile_status, &status);

    if (status == 0) {
        api.delete_shader(shader);
        return false;
    }

    GLuint program = api.create_program();
    api.attach_shader(program, shader);
    api.link_program(program);
    api.delete_shader(shader);
    api.get_programiv(program, gl_link_status, &status);

    if (status == 0) {
        api.delete_program(program);
        return false;
    }

    *out_kernel = kernel_handle(program);

    return true;
}

void gl_kernel_destroy(backend_state *state, void *kernel) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();

    if (kernel == nullptr || !gl_ensure_current(gl)) {
        return;
    }

    api.delete_program(program_name(kernel));
}

bool gl_kernel_binary_export(backend_state *state, void *kernel,
                             void **out_data, std::size_t *out_size,
                             std::uint32_t *out_format) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();

    if (kernel == nullptr || out_data == nullptr || out_size == nullptr ||
        out_format == nullptr || !gl_ensure_current(gl)) {
        return false;
    }

    const GLuint program = program_name(kernel);

    GLint formats = 0;
    api.get_programiv(program, gl_num_program_binary_formats, &formats);

    if (formats <= 0) {
        return false;
    }

    GLint length = 0;
    api.get_programiv(program, gl_program_binary_length, &length);

    if (length <= 0) {
        return false;
    }

    std::unique_ptr<unsigned char[]> blob;

    try {
        blob = std::make_unique_for_overwrite<unsigned char[]>(
            static_cast<std::size_t>(length));
    } catch (const std::bad_alloc &) {
        return false;
    }

    GLenum format = 0;
    GLsizei written = 0;

    api.get_program_binary(program, static_cast<GLsizei>(length), &written,
                           &format, blob.get());

    if (written <= 0 || format == 0) {
        return false;
    }

    *out_data = blob.release();
    *out_size = static_cast<std::size_t>(written);
    *out_format = static_cast<std::uint32_t>(format);
    return true;
}

bool gl_kernel_binary_import(backend_state *state, std::uint32_t format,
                             const void *data, std::size_t size,
                             void **out_kernel) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();

    if (data == nullptr || out_kernel == nullptr) {
        return false;
    }

    if (!gl_ensure_current(gl)) {
        return false;
    }

    GLuint program = api.create_program();

    if (program == 0) {
        return false;
    }

    api.program_binary(program, static_cast<GLenum>(format), data,
                       static_cast<GLsizei>(size));

    GLint status = 0;
    api.get_programiv(program, gl_link_status, &status);

    if (status == 0) {
        api.delete_program(program);
        return false;
    }

    *out_kernel = kernel_handle(program);

    return true;
}

bool gl_dispatch(backend_state *state, void *kernel, std::uint32_t gx,
                 std::uint32_t gy, std::uint32_t gz, const param_block *params,
                 const binding_ref *refs, std::size_t count) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();

    if (kernel == nullptr || params == nullptr || !gl_ensure_current(gl)) {
        return false;
    }

    const GLuint program = program_name(kernel);

    api.use_program(program);
    api.bind_buffer(gl_uniform_buffer, gl->params);
    api.buffer_sub_data(gl_uniform_buffer, 0, sizeof(*params), params);
    api.bind_buffer_base(gl_uniform_buffer, 0, gl->params);

    for (std::size_t i = 0; i < count; ++i) {
        const auto *buffer =
            static_cast<const gl_buffer *>(refs[i].buffer->backend);

        api.bind_buffer_base(gl_shader_storage_buffer, refs[i].slot,
                             buffer->name);
    }

    api.dispatch_compute(gx, gy, gz);

    api.memory_barrier(gl_shader_storage_barrier_bit |
                       gl_buffer_update_barrier_bit);

    for (std::size_t i = 0; i < count; ++i) {
        api.bind_buffer_base(gl_shader_storage_buffer, refs[i].slot, 0);
    }

    api.bind_buffer(gl_uniform_buffer, 0);

    return api.get_error() == gl_no_error;
}
} // namespace manotete::inference::gpu
