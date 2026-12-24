#include "manotete/inference/gpu/gl_api.h"

#include <EGL/egl.h>

namespace manotete::inference::gpu {
template <typename function_type>
bool gl_api::load_proc(const char *name, function_type &slot) {
    // EGL returns an untyped address for a typed function pointer slot; this
    // cast is the external C ABI boundary.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    *reinterpret_cast<void **>(&slot) =
        reinterpret_cast<void *>(eglGetProcAddress(name));

    return slot != nullptr;
}

gl_api &gl_api::instance() {
    static gl_api api;
    return api;
}

bool gl_api::load_procs() { return instance().resolve_procs(); }

bool gl_api::resolve_procs() {
    return load_proc("glCreateShader", create_shader_) &&
           load_proc("glShaderSource", shader_source_) &&
           load_proc("glCompileShader", compile_shader_) &&
           load_proc("glGetShaderiv", get_shaderiv_) &&
           load_proc("glGetShaderInfoLog", get_shader_info_log_) &&
           load_proc("glDeleteShader", delete_shader_) &&
           load_proc("glCreateProgram", create_program_) &&
           load_proc("glAttachShader", attach_shader_) &&
           load_proc("glLinkProgram", link_program_) &&
           load_proc("glGetProgramiv", get_programiv_) &&
           load_proc("glGetProgramInfoLog", get_program_info_log_) &&
           load_proc("glDeleteProgram", delete_program_) &&
           load_proc("glGetProgramBinary", get_program_binary_) &&
           load_proc("glProgramBinary", program_binary_) &&
           load_proc("glUseProgram", use_program_) &&
           load_proc("glGenBuffers", gen_buffers_) &&
           load_proc("glDeleteBuffers", delete_buffers_) &&
           load_proc("glBindBuffer", bind_buffer_) &&
           load_proc("glBufferStorage", buffer_storage_) &&
           load_proc("glBufferSubData", buffer_sub_data_) &&
           load_proc("glBindBufferBase", bind_buffer_base_) &&
           load_proc("glDispatchCompute", dispatch_compute_) &&
           load_proc("glMemoryBarrier", memory_barrier_) &&
           load_proc("glMapBufferRange", map_buffer_range_) &&
           load_proc("glUnmapBuffer", unmap_buffer_) &&
           load_proc("glGenVertexArrays", gen_vertex_arrays_) &&
           load_proc("glDeleteVertexArrays", delete_vertex_arrays_) &&
           load_proc("glBindVertexArray", bind_vertex_array_) &&
           load_proc("glGetError", get_error_) &&
           load_proc("glGetIntegerv", get_integerv_) &&
           load_proc("glGetString", get_string_) &&
           load_proc("glGetStringi", get_stringi_);
}

GLuint gl_api::create_shader(GLenum type) {
    return instance().create_shader_(type);
}

void gl_api::shader_source(GLuint shader, GLsizei count,
                           const GLchar *const *strings, const GLint *lengths) {
    instance().shader_source_(shader, count, strings, lengths);
}

void gl_api::compile_shader(GLuint shader) {
    instance().compile_shader_(shader);
}

void gl_api::get_shaderiv(GLuint shader, GLenum parameter, GLint *values) {
    instance().get_shaderiv_(shader, parameter, values);
}

void gl_api::get_shader_info_log(GLuint shader, GLsizei capacity,
                                 GLsizei *length, GLchar *log) {
    instance().get_shader_info_log_(shader, capacity, length, log);
}

void gl_api::delete_shader(GLuint shader) { instance().delete_shader_(shader); }

GLuint gl_api::create_program() { return instance().create_program_(); }

void gl_api::attach_shader(GLuint program, GLuint shader) {
    instance().attach_shader_(program, shader);
}

void gl_api::link_program(GLuint program) { instance().link_program_(program); }

void gl_api::get_programiv(GLuint program, GLenum parameter, GLint *values) {
    instance().get_programiv_(program, parameter, values);
}

void gl_api::get_program_info_log(GLuint program, GLsizei capacity,
                                  GLsizei *length, GLchar *log) {
    instance().get_program_info_log_(program, capacity, length, log);
}

void gl_api::delete_program(GLuint program) {
    instance().delete_program_(program);
}

void gl_api::get_program_binary(GLuint program, GLsizei capacity,
                                GLsizei *length, GLenum *format, void *data) {
    instance().get_program_binary_(program, capacity, length, format, data);
}

void gl_api::program_binary(GLuint program, GLenum format, const void *data,
                            GLsizei size) {
    instance().program_binary_(program, format, data, size);
}

void gl_api::use_program(GLuint program) { instance().use_program_(program); }

void gl_api::gen_buffers(GLsizei count, GLuint *buffers) {
    instance().gen_buffers_(count, buffers);
}

void gl_api::delete_buffers(GLsizei count, const GLuint *buffers) {
    instance().delete_buffers_(count, buffers);
}

void gl_api::bind_buffer(GLenum target, GLuint buffer) {
    instance().bind_buffer_(target, buffer);
}

void gl_api::buffer_storage(GLenum target, GLsizeiptr size, const void *data,
                            GLbitfield flags) {
    instance().buffer_storage_(target, size, data, flags);
}

void gl_api::buffer_sub_data(GLenum target, GLintptr offset, GLsizeiptr size,
                             const void *data) {
    instance().buffer_sub_data_(target, offset, size, data);
}

void gl_api::bind_buffer_base(GLenum target, GLuint index, GLuint buffer) {
    instance().bind_buffer_base_(target, index, buffer);
}

void gl_api::dispatch_compute(GLuint gx, GLuint gy, GLuint gz) {
    instance().dispatch_compute_(gx, gy, gz);
}

void gl_api::memory_barrier(GLbitfield barriers) {
    instance().memory_barrier_(barriers);
}

void *gl_api::map_buffer_range(GLenum target, GLintptr offset,
                               GLsizeiptr length, GLbitfield access) {
    return instance().map_buffer_range_(target, offset, length, access);
}

GLboolean gl_api::unmap_buffer(GLenum target) {
    return instance().unmap_buffer_(target);
}

void gl_api::gen_vertex_arrays(GLsizei count, GLuint *arrays) {
    instance().gen_vertex_arrays_(count, arrays);
}

void gl_api::delete_vertex_arrays(GLsizei count, const GLuint *arrays) {
    instance().delete_vertex_arrays_(count, arrays);
}

void gl_api::bind_vertex_array(GLuint array) {
    instance().bind_vertex_array_(array);
}

GLenum gl_api::get_error() { return instance().get_error_(); }

void gl_api::get_integerv(GLenum parameter, GLint *values) {
    instance().get_integerv_(parameter, values);
}

const GLubyte *gl_api::get_string(GLenum name) {
    return instance().get_string_(name);
}

const GLubyte *gl_api::get_stringi(GLenum name, GLuint index) {
    return instance().get_stringi_(name, index);
}
} // namespace manotete::inference::gpu
