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

extern gl_create_shader_t gl_create_shader;
extern gl_shader_source_t gl_shader_source;
extern gl_compile_shader_t gl_compile_shader;
extern gl_get_shaderiv_t gl_get_shaderiv;
extern gl_get_shader_info_log_t gl_get_shader_info_log;
extern gl_delete_shader_t gl_delete_shader;
extern gl_create_program_t gl_create_program;
extern gl_attach_shader_t gl_attach_shader;
extern gl_link_program_t gl_link_program;
extern gl_get_programiv_t gl_get_programiv;
extern gl_get_program_info_log_t gl_get_program_info_log;
extern gl_delete_program_t gl_delete_program;
extern gl_get_program_binary_t gl_get_program_binary;
extern gl_program_binary_t gl_program_binary;
extern gl_use_program_t gl_use_program;
extern gl_gen_buffers_t gl_gen_buffers;
extern gl_delete_buffers_t gl_delete_buffers;
extern gl_bind_buffer_t gl_bind_buffer;
extern gl_buffer_storage_t gl_buffer_storage;
extern gl_buffer_sub_data_t gl_buffer_sub_data;
extern gl_bind_buffer_base_t gl_bind_buffer_base;
extern gl_dispatch_compute_t gl_dispatch_compute;
extern gl_memory_barrier_t gl_memory_barrier;
extern gl_map_buffer_range_t gl_map_buffer_range;
extern gl_unmap_buffer_t gl_unmap_buffer;
extern gl_gen_vertex_arrays_t gl_gen_vertex_arrays;
extern gl_delete_vertex_arrays_t gl_delete_vertex_arrays;
extern gl_bind_vertex_array_t gl_bind_vertex_array;
extern gl_get_error_t gl_get_error;
extern gl_get_integerv_t gl_get_integerv;
extern gl_get_string_t gl_get_string;
extern gl_get_stringi_t gl_get_stringi;

/** EGL display, context and the buffers shared by every dispatch. */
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

/** Makes the context current on a thread, flagging it lost when EGL says so. */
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
