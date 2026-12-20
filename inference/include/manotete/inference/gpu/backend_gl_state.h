#ifndef MANOTETE_INFERENCE_GPU_BACKEND_GL_STATE_H
#define MANOTETE_INFERENCE_GPU_BACKEND_GL_STATE_H

#include <cstddef>
#include <cstdint>
#include <span>

#include <EGL/egl.h>

#include "manotete/inference/gpu/backend.h"

namespace manotete::inference::gpu {
inline constexpr std::uint32_t gl_compute_shader = 0x91B9u;
inline constexpr std::uint32_t gl_compile_status = 0x8B81u;
inline constexpr std::uint32_t gl_link_status = 0x8B82u;
inline constexpr std::uint32_t gl_shader_storage_buffer = 0x90D2u;
inline constexpr std::uint32_t gl_uniform_buffer = 0x8A11u;
inline constexpr std::uint32_t gl_dynamic_storage_bit = 0x0100u;
inline constexpr std::uint32_t gl_map_read_bit = 0x0001u;
inline constexpr std::uint32_t gl_map_write_bit = 0x0002u;
inline constexpr std::uint32_t gl_shader_storage_barrier_bit = 0x2000u;
inline constexpr std::uint32_t gl_buffer_update_barrier_bit = 0x0200u;
inline constexpr std::uint32_t gl_num_extensions = 0x821Du;
inline constexpr std::uint32_t gl_extensions = 0x1F03u;
inline constexpr std::uint32_t gl_version = 0x1F02u;
inline constexpr std::uint32_t gl_renderer = 0x1F01u;
inline constexpr std::uint32_t gl_program_binary_length = 0x8741u;
inline constexpr std::uint32_t gl_num_program_binary_formats = 0x87FEu;
inline constexpr std::uint32_t gl_dedicated_vidmem_nvx = 0x9047u;
inline constexpr std::uint32_t gl_no_error = 0u;

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLboolean = unsigned char;
using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;
using GLbitfield = unsigned int;
using GLubyte = unsigned char;

using gl_create_shader_t = GLuint (*)(GLenum);

using gl_shader_source_t = void (*)(GLuint, GLsizei, const GLchar *const *,
                                    const GLint *);

using gl_compile_shader_t = void (*)(GLuint);
using gl_get_shaderiv_t = void (*)(GLuint, GLenum, GLint *);
using gl_get_shader_info_log_t = void (*)(GLuint, GLsizei, GLsizei *, GLchar *);
using gl_delete_shader_t = void (*)(GLuint);
using gl_create_program_t = GLuint (*)(void);
using gl_attach_shader_t = void (*)(GLuint, GLuint);
using gl_link_program_t = void (*)(GLuint);
using gl_get_programiv_t = void (*)(GLuint, GLenum, GLint *);

using gl_get_program_info_log_t = void (*)(GLuint, GLsizei, GLsizei *,
                                           GLchar *);

using gl_delete_program_t = void (*)(GLuint);

using gl_get_program_binary_t = void (*)(GLuint, GLsizei, GLsizei *, GLenum *,
                                         void *);

using gl_program_binary_t = void (*)(GLuint, GLenum, const void *, GLsizei);
using gl_use_program_t = void (*)(GLuint);
using gl_gen_buffers_t = void (*)(GLsizei, GLuint *);
using gl_delete_buffers_t = void (*)(GLsizei, const GLuint *);
using gl_bind_buffer_t = void (*)(GLenum, GLuint);

using gl_buffer_storage_t = void (*)(GLenum, GLsizeiptr, const void *,
                                     GLbitfield);

using gl_buffer_sub_data_t = void (*)(GLenum, GLintptr, GLsizeiptr,
                                      const void *);

using gl_bind_buffer_base_t = void (*)(GLenum, GLuint, GLuint);
using gl_dispatch_compute_t = void (*)(GLuint, GLuint, GLuint);
using gl_memory_barrier_t = void (*)(GLbitfield);

using gl_map_buffer_range_t = void *(*)(GLenum, GLintptr, GLsizeiptr,
                                        GLbitfield);

using gl_unmap_buffer_t = GLboolean (*)(GLenum);
using gl_gen_vertex_arrays_t = void (*)(GLsizei, GLuint *);
using gl_delete_vertex_arrays_t = void (*)(GLsizei, const GLuint *);
using gl_bind_vertex_array_t = void (*)(GLuint);
using gl_get_error_t = GLenum (*)(void);
using gl_get_integerv_t = void (*)(GLenum, GLint *);
using gl_get_string_t = const GLubyte *(*)(GLenum);
using gl_get_stringi_t = const GLubyte *(*)(GLenum, GLuint);

/// The GL entry points resolved from EGL at backend creation, held in one
/// state object the GL backend's translation units share.
struct gl_api {
    static gl_api &instance();

    gl_create_shader_t create_shader = nullptr;
    gl_shader_source_t shader_source = nullptr;
    gl_compile_shader_t compile_shader = nullptr;
    gl_get_shaderiv_t get_shaderiv = nullptr;
    gl_get_shader_info_log_t get_shader_info_log = nullptr;
    gl_delete_shader_t delete_shader = nullptr;
    gl_create_program_t create_program = nullptr;
    gl_attach_shader_t attach_shader = nullptr;
    gl_link_program_t link_program = nullptr;
    gl_get_programiv_t get_programiv = nullptr;
    gl_get_program_info_log_t get_program_info_log = nullptr;
    gl_delete_program_t delete_program = nullptr;
    gl_get_program_binary_t get_program_binary = nullptr;
    gl_program_binary_t program_binary = nullptr;
    gl_use_program_t use_program = nullptr;
    gl_gen_buffers_t gen_buffers = nullptr;
    gl_delete_buffers_t delete_buffers = nullptr;
    gl_bind_buffer_t bind_buffer = nullptr;
    gl_buffer_storage_t buffer_storage = nullptr;
    gl_buffer_sub_data_t buffer_sub_data = nullptr;
    gl_bind_buffer_base_t bind_buffer_base = nullptr;
    gl_dispatch_compute_t dispatch_compute = nullptr;
    gl_memory_barrier_t memory_barrier = nullptr;
    gl_map_buffer_range_t map_buffer_range = nullptr;
    gl_unmap_buffer_t unmap_buffer = nullptr;
    gl_gen_vertex_arrays_t gen_vertex_arrays = nullptr;
    gl_delete_vertex_arrays_t delete_vertex_arrays = nullptr;
    gl_bind_vertex_array_t bind_vertex_array = nullptr;
    gl_get_error_t get_error = nullptr;
    gl_get_integerv_t get_integerv = nullptr;
    gl_get_string_t get_string = nullptr;
    gl_get_stringi_t get_stringi = nullptr;
};

/// EGL display, context and the buffers shared by every dispatch.
struct gpu_gl {
    EGLDisplay display;
    EGLContext context;
    EGLSurface surface;
    GLuint vao;
    GLuint params;
    bool context_lost;
    std::size_t adapter_total;
    char adapter_version[128];
    char adapter_renderer[160];
};

struct gl_buffer {
    GLuint name;
};

/// Makes the context current on a thread, flagging it lost when EGL says so.
bool gl_ensure_current(gpu_gl *gl);

bool gl_backend_create(backend_state *state);
void gl_backend_destroy(backend_state *state);

bool gl_buffer_create(backend_state *state, buffer *record);
void gl_buffer_destroy(backend_state *state, buffer *record);

bool gl_buffer_upload(backend_state *state, const buffer *record,
                      std::span<const std::byte> data, std::size_t offset);

bool gl_buffer_download(backend_state *state, const buffer *record,
                        std::span<std::byte> data, std::size_t offset);

bool gl_kernel_compile(backend_state *state, const void *code, std::size_t size,
                       void **out_kernel);

void gl_kernel_destroy(backend_state *state, void *kernel);

bool gl_kernel_binary_export(backend_state *state, void *kernel,
                             void **out_data, std::size_t *out_size,
                             std::uint32_t *out_format);

bool gl_kernel_binary_import(backend_state *state, std::uint32_t format,
                             const void *data, std::size_t size,
                             void **out_kernel);

bool gl_dispatch(backend_state *state, void *kernel, std::uint32_t gx,
                 std::uint32_t gy, std::uint32_t gz, const param_block *params,
                 const binding_ref *refs, std::size_t count);

bool gl_device_lost(const backend_state *state);

std::size_t gl_adapter_total_bytes(const backend_state *state);

void gl_fingerprint(const backend_state *state, std::uint64_t *out_hash);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_BACKEND_GL_STATE_H
