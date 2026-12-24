#ifndef MANOTETE_INFERENCE_GPU_GL_API_H
#define MANOTETE_INFERENCE_GPU_GL_API_H

#include <cstddef>
#include <cstdint>

namespace manotete::inference::gpu {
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

/// The GL entry points resolved from EGL and shared by the GL backend's
/// translation units.
class gl_api {
  public:
    /// Resolves the entry points against the currently bound EGL context.
    /// @return True when every required entry point is available.
    static bool load_procs();

    static GLuint create_shader(GLenum type);

    static void shader_source(GLuint shader, GLsizei count,
                              const GLchar *const *strings,
                              const GLint *lengths);

    static void compile_shader(GLuint shader);
    static void get_shaderiv(GLuint shader, GLenum parameter, GLint *values);

    static void get_shader_info_log(GLuint shader, GLsizei capacity,
                                    GLsizei *length, GLchar *log);

    static void delete_shader(GLuint shader);
    static GLuint create_program();
    static void attach_shader(GLuint program, GLuint shader);
    static void link_program(GLuint program);
    static void get_programiv(GLuint program, GLenum parameter, GLint *values);

    static void get_program_info_log(GLuint program, GLsizei capacity,
                                     GLsizei *length, GLchar *log);

    static void delete_program(GLuint program);

    static void get_program_binary(GLuint program, GLsizei capacity,
                                   GLsizei *length, GLenum *format, void *data);

    static void program_binary(GLuint program, GLenum format, const void *data,
                               GLsizei size);

    static void use_program(GLuint program);
    static void gen_buffers(GLsizei count, GLuint *buffers);
    static void delete_buffers(GLsizei count, const GLuint *buffers);
    static void bind_buffer(GLenum target, GLuint buffer);

    static void buffer_storage(GLenum target, GLsizeiptr size, const void *data,
                               GLbitfield flags);

    static void buffer_sub_data(GLenum target, GLintptr offset, GLsizeiptr size,
                                const void *data);

    static void bind_buffer_base(GLenum target, GLuint index, GLuint buffer);
    static void dispatch_compute(GLuint gx, GLuint gy, GLuint gz);
    static void memory_barrier(GLbitfield barriers);

    static void *map_buffer_range(GLenum target, GLintptr offset,
                                  GLsizeiptr length, GLbitfield access);

    static GLboolean unmap_buffer(GLenum target);
    static void gen_vertex_arrays(GLsizei count, GLuint *arrays);
    static void delete_vertex_arrays(GLsizei count, const GLuint *arrays);
    static void bind_vertex_array(GLuint array);
    static GLenum get_error();
    static void get_integerv(GLenum parameter, GLint *values);
    static const GLubyte *get_string(GLenum name);
    static const GLubyte *get_stringi(GLenum name, GLuint index);

  private:
    static gl_api &instance();
    bool resolve_procs();

    template <typename function_type>
    static bool load_proc(const char *name, function_type &slot);

    gl_create_shader_t create_shader_ = nullptr;
    gl_shader_source_t shader_source_ = nullptr;
    gl_compile_shader_t compile_shader_ = nullptr;
    gl_get_shaderiv_t get_shaderiv_ = nullptr;
    gl_get_shader_info_log_t get_shader_info_log_ = nullptr;
    gl_delete_shader_t delete_shader_ = nullptr;
    gl_create_program_t create_program_ = nullptr;
    gl_attach_shader_t attach_shader_ = nullptr;
    gl_link_program_t link_program_ = nullptr;
    gl_get_programiv_t get_programiv_ = nullptr;
    gl_get_program_info_log_t get_program_info_log_ = nullptr;
    gl_delete_program_t delete_program_ = nullptr;
    gl_get_program_binary_t get_program_binary_ = nullptr;
    gl_program_binary_t program_binary_ = nullptr;
    gl_use_program_t use_program_ = nullptr;
    gl_gen_buffers_t gen_buffers_ = nullptr;
    gl_delete_buffers_t delete_buffers_ = nullptr;
    gl_bind_buffer_t bind_buffer_ = nullptr;
    gl_buffer_storage_t buffer_storage_ = nullptr;
    gl_buffer_sub_data_t buffer_sub_data_ = nullptr;
    gl_bind_buffer_base_t bind_buffer_base_ = nullptr;
    gl_dispatch_compute_t dispatch_compute_ = nullptr;
    gl_memory_barrier_t memory_barrier_ = nullptr;
    gl_map_buffer_range_t map_buffer_range_ = nullptr;
    gl_unmap_buffer_t unmap_buffer_ = nullptr;
    gl_gen_vertex_arrays_t gen_vertex_arrays_ = nullptr;
    gl_delete_vertex_arrays_t delete_vertex_arrays_ = nullptr;
    gl_bind_vertex_array_t bind_vertex_array_ = nullptr;
    gl_get_error_t get_error_ = nullptr;
    gl_get_integerv_t get_integerv_ = nullptr;
    gl_get_string_t get_string_ = nullptr;
    gl_get_stringi_t get_stringi_ = nullptr;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_GL_API_H
