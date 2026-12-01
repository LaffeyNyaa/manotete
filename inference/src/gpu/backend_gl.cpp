#include "mano/inference/gpu/backend.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <new>
#include <utility>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>

namespace mano::inference::gpu {
namespace {

constexpr std::uint32_t gl_compute_shader = 0x91B9u;
constexpr std::uint32_t gl_compile_status = 0x8B81u;
constexpr std::uint32_t gl_link_status = 0x8B82u;
constexpr std::uint32_t gl_shader_storage_buffer = 0x90D2u;
constexpr std::uint32_t gl_uniform_buffer = 0x8A11u;
constexpr std::uint32_t gl_dynamic_storage_bit = 0x0100u;
constexpr std::uint32_t gl_map_read_bit = 0x0001u;
constexpr std::uint32_t gl_map_write_bit = 0x0002u;
constexpr std::uint32_t gl_shader_storage_barrier_bit = 0x2000u;
constexpr std::uint32_t gl_buffer_update_barrier_bit = 0x0200u;
constexpr std::uint32_t gl_num_extensions = 0x821Du;
constexpr std::uint32_t gl_extensions = 0x1F03u;
constexpr std::uint32_t gl_version = 0x1F02u;
constexpr std::uint32_t gl_renderer = 0x1F01u;
constexpr std::uint32_t gl_program_binary_length = 0x8741u;
constexpr std::uint32_t gl_num_program_binary_formats = 0x87FEu;
constexpr std::uint32_t gl_dedicated_vidmem_nvx = 0x9047u;
constexpr std::uint32_t gl_no_error = 0u;

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

#ifndef PFNEGLGETPLATFORMDISPLAYEXTPROC
typedef EGLDisplay (*PFNEGLGETPLATFORMDISPLAYEXTPROC)(
    EGLenum platform, void *native_display, const EGLint *attrib_list);
#endif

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

gl_create_shader_t gl_create_shader;
gl_shader_source_t gl_shader_source;
gl_compile_shader_t gl_compile_shader;
gl_get_shaderiv_t gl_get_shaderiv;
gl_get_shader_info_log_t gl_get_shader_info_log;
gl_delete_shader_t gl_delete_shader;
gl_create_program_t gl_create_program;
gl_attach_shader_t gl_attach_shader;
gl_link_program_t gl_link_program;
gl_get_programiv_t gl_get_programiv;
gl_get_program_info_log_t gl_get_program_info_log;
gl_delete_program_t gl_delete_program;
gl_get_program_binary_t gl_get_program_binary;
gl_program_binary_t gl_program_binary;
gl_use_program_t gl_use_program;
gl_gen_buffers_t gl_gen_buffers;
gl_delete_buffers_t gl_delete_buffers;
gl_bind_buffer_t gl_bind_buffer;
gl_buffer_storage_t gl_buffer_storage;
gl_buffer_sub_data_t gl_buffer_sub_data;
gl_bind_buffer_base_t gl_bind_buffer_base;
gl_dispatch_compute_t gl_dispatch_compute;
gl_memory_barrier_t gl_memory_barrier;
gl_map_buffer_range_t gl_map_buffer_range;
gl_unmap_buffer_t gl_unmap_buffer;
gl_gen_vertex_arrays_t gl_gen_vertex_arrays;
gl_delete_vertex_arrays_t gl_delete_vertex_arrays;
gl_bind_vertex_array_t gl_bind_vertex_array;
gl_get_error_t gl_get_error;
gl_get_integerv_t gl_get_integerv;
gl_get_string_t gl_get_string;
gl_get_stringi_t gl_get_stringi;

struct gl_buffer {
    GLuint name;
};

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

void backend_destroy(backend_state *state);

bool load_procs() {
    struct gl_proc {
        const char *name;
        void **target;
    };

    static const gl_proc procs[] = {
        {"glCreateShader", reinterpret_cast<void **>(&gl_create_shader)},
        {"glShaderSource", reinterpret_cast<void **>(&gl_shader_source)},
        {"glCompileShader", reinterpret_cast<void **>(&gl_compile_shader)},
        {"glGetShaderiv", reinterpret_cast<void **>(&gl_get_shaderiv)},

        {"glGetShaderInfoLog",
         reinterpret_cast<void **>(&gl_get_shader_info_log)},

        {"glDeleteShader", reinterpret_cast<void **>(&gl_delete_shader)},
        {"glCreateProgram", reinterpret_cast<void **>(&gl_create_program)},
        {"glAttachShader", reinterpret_cast<void **>(&gl_attach_shader)},
        {"glLinkProgram", reinterpret_cast<void **>(&gl_link_program)},
        {"glGetProgramiv", reinterpret_cast<void **>(&gl_get_programiv)},

        {"glGetProgramInfoLog",
         reinterpret_cast<void **>(&gl_get_program_info_log)},

        {"glDeleteProgram", reinterpret_cast<void **>(&gl_delete_program)},

        {"glGetProgramBinary",
         reinterpret_cast<void **>(&gl_get_program_binary)},

        {"glProgramBinary", reinterpret_cast<void **>(&gl_program_binary)},
        {"glUseProgram", reinterpret_cast<void **>(&gl_use_program)},
        {"glGenBuffers", reinterpret_cast<void **>(&gl_gen_buffers)},
        {"glDeleteBuffers", reinterpret_cast<void **>(&gl_delete_buffers)},
        {"glBindBuffer", reinterpret_cast<void **>(&gl_bind_buffer)},
        {"glBufferStorage", reinterpret_cast<void **>(&gl_buffer_storage)},
        {"glBufferSubData", reinterpret_cast<void **>(&gl_buffer_sub_data)},
        {"glBindBufferBase", reinterpret_cast<void **>(&gl_bind_buffer_base)},
        {"glDispatchCompute", reinterpret_cast<void **>(&gl_dispatch_compute)},
        {"glMemoryBarrier", reinterpret_cast<void **>(&gl_memory_barrier)},
        {"glMapBufferRange", reinterpret_cast<void **>(&gl_map_buffer_range)},
        {"glUnmapBuffer", reinterpret_cast<void **>(&gl_unmap_buffer)},
        {"glGenVertexArrays", reinterpret_cast<void **>(&gl_gen_vertex_arrays)},

        {"glDeleteVertexArrays",
         reinterpret_cast<void **>(&gl_delete_vertex_arrays)},

        {"glBindVertexArray", reinterpret_cast<void **>(&gl_bind_vertex_array)},
        {"glGetError", reinterpret_cast<void **>(&gl_get_error)},
        {"glGetIntegerv", reinterpret_cast<void **>(&gl_get_integerv)},
        {"glGetString", reinterpret_cast<void **>(&gl_get_string)},
        {"glGetStringi", reinterpret_cast<void **>(&gl_get_stringi)},
    };

    for (std::size_t i = 0; i < sizeof(procs) / sizeof(procs[0]); ++i) {
        *procs[i].target =
            reinterpret_cast<void *>(eglGetProcAddress(procs[i].name));

        if (*procs[i].target == nullptr) {
            return false;
        }
    }

    return true;
}

bool make_current(gpu_gl *gl, EGLConfig config, EGLDisplay display,
                  EGLContext context) {
    if (eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) {
        return true;
    }

    const EGLint surface_attribs[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    gl->surface = eglCreatePbufferSurface(display, config, surface_attribs);

    if (gl->surface == EGL_NO_SURFACE) {
        return false;
    }

    return eglMakeCurrent(display, gl->surface, gl->surface, context);
}

class display_registry {
  public:
    bool acquire(EGLDisplay display) {
        const std::lock_guard<std::mutex> lock(mutex_);

        for (std::pair<EGLDisplay, int> &entry : users_) {
            if (entry.first != display) {
                continue;
            }

            ++entry.second;
            return true;
        }

        if (!eglInitialize(display, nullptr, nullptr)) {
            return false;
        }

        users_.emplace_back(display, 1);
        return true;
    }

    void release(EGLDisplay display) {
        if (display == EGL_NO_DISPLAY) {
            return;
        }

        const std::lock_guard<std::mutex> lock(mutex_);

        for (std::size_t i = 0; i < users_.size(); ++i) {
            std::pair<EGLDisplay, int> &entry = users_[i];

            if (entry.first != display) {
                continue;
            }

            if (--entry.second != 0) {
                return;
            }

            users_.erase(users_.begin() + static_cast<std::ptrdiff_t>(i));

            eglTerminate(display);
            return;
        }
    }

  private:
    std::mutex mutex_;
    std::vector<std::pair<EGLDisplay, int>> users_;
};

display_registry &displays() {
    static display_registry instance;
    return instance;
}

bool init_display(gpu_gl *gl) {
    static const EGLint config_attribs[] = {EGL_SURFACE_TYPE,
                                            EGL_PBUFFER_BIT,
                                            EGL_RENDERABLE_TYPE,
                                            EGL_OPENGL_BIT,
                                            EGL_RED_SIZE,
                                            8,
                                            EGL_GREEN_SIZE,
                                            8,
                                            EGL_BLUE_SIZE,
                                            8,
                                            EGL_ALPHA_SIZE,
                                            8,
                                            EGL_NONE};

    static const EGLint fallback_attribs[] = {EGL_RENDERABLE_TYPE,
                                              EGL_OPENGL_BIT, EGL_NONE};

    static const EGLint context_attribs[] = {
        EGL_CONTEXT_MAJOR_VERSION,
        4,
        EGL_CONTEXT_MINOR_VERSION,
        4,
        EGL_CONTEXT_OPENGL_PROFILE_MASK,
        EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
        EGL_NONE};

    const auto get_platform_display =
        reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
            eglGetProcAddress("eglGetPlatformDisplayEXT"));

    if (get_platform_display != nullptr) {
        gl->display = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA,
                                           EGL_DEFAULT_DISPLAY, nullptr);
    }

    if (gl->display == EGL_NO_DISPLAY) {
        gl->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    }

    if (gl->display == EGL_NO_DISPLAY || !displays().acquire(gl->display) ||
        !eglBindAPI(EGL_OPENGL_API)) {
        return false;
    }

    EGLConfig config = nullptr;
    EGLint count = 0;

    if (!eglChooseConfig(gl->display, config_attribs, &config, 1, &count) ||
        count != 1) {
        config = nullptr;
        count = 0;

        if (!eglChooseConfig(gl->display, fallback_attribs, &config, 1,
                             &count) ||
            count != 1) {
            return false;
        }
    }

    gl->context =
        eglCreateContext(gl->display, config, EGL_NO_CONTEXT, context_attribs);

    if (gl->context == EGL_NO_CONTEXT ||
        !make_current(gl, config, gl->display, gl->context)) {
        return false;
    }

    return load_procs();
}

bool has_extension(const char *name) {
    GLint count = 0;
    gl_get_integerv(gl_num_extensions, &count);

    for (GLint i = 0; i < count; ++i) {
        const GLubyte *extension =
            gl_get_stringi(gl_extensions, static_cast<GLuint>(i));

        if (extension != nullptr &&
            std::strcmp(reinterpret_cast<const char *>(extension), name) == 0) {
            return true;
        }
    }

    return false;
}

void copy_string(char *target, std::size_t capacity, const GLubyte *source) {
    std::size_t length =
        source != nullptr ? std::strlen(reinterpret_cast<const char *>(source))
                          : 0;

    if (length >= capacity) {
        length = capacity - 1;
    }

    if (length != 0) {
        std::memcpy(target, source, length);
    }

    target[length] = '\0';
}

void query_adapter(gpu_gl *gl) {
    copy_string(gl->adapter_version, sizeof(gl->adapter_version),
                gl_get_string(gl_version));

    copy_string(gl->adapter_renderer, sizeof(gl->adapter_renderer),
                gl_get_string(gl_renderer));

    if (!has_extension("GL_NVX_gpu_memory_info")) {
        return;
    }

    GLint kilobytes = 0;
    gl_get_integerv(gl_dedicated_vidmem_nvx, &kilobytes);

    if (kilobytes > 0) {
        gl->adapter_total = static_cast<std::size_t>(kilobytes) * 1024u;
    }
}

bool ensure_current(gpu_gl *gl) {
    if (gl == nullptr || gl->context == EGL_NO_CONTEXT) {
        return false;
    }

    if (eglGetCurrentContext() == gl->context) {
        return true;
    }

    eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

    if (eglMakeCurrent(gl->display, gl->surface, gl->surface, gl->context)) {
        return true;
    }

    const EGLint error = eglGetError();

    if (error == EGL_BAD_DISPLAY || error == EGL_BAD_CONTEXT) {
        gl->context_lost = true;
    }

    return false;
}

bool backend_create(backend_state *state) {
    auto *gl = new (std::nothrow) gpu_gl();

    if (gl == nullptr) {
        return false;
    }

    gl->display = EGL_NO_DISPLAY;
    gl->context = EGL_NO_CONTEXT;
    gl->surface = EGL_NO_SURFACE;
    gl->context_lost = false;

    state->platform = gl;

    if (!init_display(gl)) {
        backend_destroy(state);
        return false;
    }

    gl_gen_vertex_arrays(1, &gl->vao);
    gl_bind_vertex_array(gl->vao);
    gl_gen_buffers(1, &gl->params);
    gl_bind_buffer(gl_uniform_buffer, gl->params);

    gl_buffer_storage(gl_uniform_buffer, 64, nullptr,
                      gl_dynamic_storage_bit | gl_map_write_bit);

    gl_bind_buffer(gl_uniform_buffer, 0);

    if (gl_get_error() != gl_no_error) {
        backend_destroy(state);
        return false;
    }

    query_adapter(gl);
    return true;
}

void backend_destroy(backend_state *state) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (gl == nullptr) {
        return;
    }

    if (ensure_current(gl)) {
        if (gl->params != 0) {
            gl_delete_buffers(1, &gl->params);
        }

        if (gl->vao != 0) {
            gl_delete_vertex_arrays(1, &gl->vao);
        }
    }

    if (gl->display != EGL_NO_DISPLAY) {
        if (gl->context != EGL_NO_CONTEXT) {
            eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                           EGL_NO_CONTEXT);

            eglDestroyContext(gl->display, gl->context);
        }

        if (gl->surface != EGL_NO_SURFACE) {
            eglDestroySurface(gl->display, gl->surface);
        }

        displays().release(gl->display);
    }

    delete gl;
    state->platform = nullptr;
}

bool buffer_create(backend_state *state, buffer *record) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (!ensure_current(gl)) {
        return false;
    }

    auto *buffer = new (std::nothrow) gl_buffer();

    if (buffer == nullptr) {
        return false;
    }

    gl_gen_buffers(1, &buffer->name);
    gl_bind_buffer(gl_shader_storage_buffer, buffer->name);

    gl_buffer_storage(
        gl_shader_storage_buffer, static_cast<GLsizeiptr>(record->bytes),
        nullptr, gl_dynamic_storage_bit | gl_map_read_bit | gl_map_write_bit);

    gl_bind_buffer(gl_shader_storage_buffer, 0);

    if (gl_get_error() != gl_no_error) {
        gl_delete_buffers(1, &buffer->name);
        delete buffer;
        return false;
    }

    record->backend = buffer;
    return true;
}

void buffer_destroy(backend_state *state, buffer *record) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    auto *buffer = static_cast<gl_buffer *>(record->backend);

    if (buffer == nullptr) {
        return;
    }

    if (ensure_current(gl)) {
        gl_delete_buffers(1, &buffer->name);
    }

    delete buffer;
    record->backend = nullptr;
}

bool buffer_upload(backend_state *state, const buffer *record, const void *data,
                   std::size_t bytes, std::size_t offset) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    const auto *buffer = static_cast<const gl_buffer *>(record->backend);

    if (!ensure_current(gl) || buffer == nullptr || data == nullptr) {
        return false;
    }

    gl_bind_buffer(gl_shader_storage_buffer, buffer->name);

    gl_buffer_sub_data(gl_shader_storage_buffer, static_cast<GLintptr>(offset),
                       static_cast<GLsizeiptr>(bytes), data);

    gl_bind_buffer(gl_shader_storage_buffer, 0);

    return gl_get_error() == gl_no_error;
}

bool buffer_download(backend_state *state, const buffer *record, void *data,
                     std::size_t bytes, std::size_t offset) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    const auto *buffer = static_cast<const gl_buffer *>(record->backend);

    if (!ensure_current(gl) || buffer == nullptr || data == nullptr) {
        return false;
    }

    const GLintptr aligned_start =
        static_cast<GLintptr>(offset) & ~static_cast<GLintptr>(63);

    const GLsizeiptr length =
        static_cast<GLsizeiptr>(offset -
                                static_cast<std::size_t>(aligned_start)) +
        static_cast<GLsizeiptr>(bytes);

    gl_bind_buffer(gl_shader_storage_buffer, buffer->name);
    gl_memory_barrier(gl_buffer_update_barrier_bit);

    void *mapped = gl_map_buffer_range(gl_shader_storage_buffer, aligned_start,
                                       length, gl_map_read_bit);

    if (mapped == nullptr) {
        gl_bind_buffer(gl_shader_storage_buffer, 0);
        return false;
    }

    std::memcpy(data,
                static_cast<const unsigned char *>(mapped) +
                    (offset - static_cast<std::size_t>(aligned_start)),
                bytes);

    const GLboolean unmapped = gl_unmap_buffer(gl_shader_storage_buffer);

    gl_bind_buffer(gl_shader_storage_buffer, 0);

    return unmapped != 0 && gl_get_error() == gl_no_error;
}

bool kernel_compile(backend_state *state, const char *name, const void *code,
                    std::size_t size, void **out_kernel) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    (void)name;

    if (!ensure_current(gl) || code == nullptr || out_kernel == nullptr) {
        return false;
    }

    GLuint shader = gl_create_shader(gl_compute_shader);
    const GLchar *source = static_cast<const GLchar *>(code);
    const GLint length = static_cast<GLint>(size);
    gl_shader_source(shader, 1, &source, &length);
    gl_compile_shader(shader);

    GLint status = 0;
    gl_get_shaderiv(shader, gl_compile_status, &status);

    if (status == 0) {
        gl_delete_shader(shader);
        return false;
    }

    GLuint program = gl_create_program();
    gl_attach_shader(program, shader);
    gl_link_program(program);
    gl_delete_shader(shader);
    gl_get_programiv(program, gl_link_status, &status);

    if (status == 0) {
        gl_delete_program(program);
        return false;
    }

    *out_kernel =
        reinterpret_cast<void *>(static_cast<std::uintptr_t>(program));

    return true;
}

void kernel_destroy(backend_state *state, void *kernel) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (kernel == nullptr || !ensure_current(gl)) {
        return;
    }

    gl_delete_program(
        static_cast<GLuint>(reinterpret_cast<std::uintptr_t>(kernel)));
}

bool kernel_binary_export(backend_state *state, void *kernel, void **out_data,
                          std::size_t *out_size, std::uint32_t *out_format) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (kernel == nullptr || out_data == nullptr || out_size == nullptr ||
        out_format == nullptr || !ensure_current(gl)) {
        return false;
    }

    const GLuint program =
        static_cast<GLuint>(reinterpret_cast<std::uintptr_t>(kernel));

    GLint formats = 0;
    gl_get_programiv(program, gl_num_program_binary_formats, &formats);

    if (formats <= 0) {
        return false;
    }

    GLint length = 0;
    gl_get_programiv(program, gl_program_binary_length, &length);

    if (length <= 0) {
        return false;
    }

    auto *blob =
        new (std::nothrow) unsigned char[static_cast<std::size_t>(length)];

    if (blob == nullptr) {
        return false;
    }

    GLenum format = 0;
    GLsizei written = 0;

    gl_get_program_binary(program, static_cast<GLsizei>(length), &written,
                          &format, blob);

    if (written <= 0 || format == 0) {
        delete[] blob;
        return false;
    }

    *out_data = blob;
    *out_size = static_cast<std::size_t>(written);
    *out_format = static_cast<std::uint32_t>(format);
    return true;
}

bool kernel_binary_import(backend_state *state, std::uint32_t format,
                          const void *data, std::size_t size,
                          void **out_kernel) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (data == nullptr || out_kernel == nullptr) {
        return false;
    }

    if (!ensure_current(gl)) {
        return false;
    }

    GLuint program = gl_create_program();

    if (program == 0) {
        return false;
    }

    gl_program_binary(program, static_cast<GLenum>(format), data,
                      static_cast<GLsizei>(size));

    GLint status = 0;
    gl_get_programiv(program, gl_link_status, &status);

    if (status == 0) {
        gl_delete_program(program);
        return false;
    }

    *out_kernel =
        reinterpret_cast<void *>(static_cast<std::uintptr_t>(program));

    return true;
}

bool dispatch(backend_state *state, void *kernel, std::uint32_t gx,
              std::uint32_t gy, std::uint32_t gz, const param_block *params,
              const binding_ref *refs, std::size_t count) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (kernel == nullptr || params == nullptr || !ensure_current(gl)) {
        return false;
    }

    const GLuint program =
        static_cast<GLuint>(reinterpret_cast<std::uintptr_t>(kernel));

    gl_use_program(program);
    gl_bind_buffer(gl_uniform_buffer, gl->params);
    gl_buffer_sub_data(gl_uniform_buffer, 0, sizeof(*params), params);
    gl_bind_buffer_base(gl_uniform_buffer, 0, gl->params);

    for (std::size_t i = 0; i < count; ++i) {
        const auto *buffer =
            static_cast<const gl_buffer *>(refs[i].buffer->backend);

        gl_bind_buffer_base(gl_shader_storage_buffer, refs[i].slot,
                            buffer->name);
    }

    gl_dispatch_compute(gx, gy, gz);

    gl_memory_barrier(gl_shader_storage_barrier_bit |
                      gl_buffer_update_barrier_bit);

    for (std::size_t i = 0; i < count; ++i) {
        gl_bind_buffer_base(gl_shader_storage_buffer, refs[i].slot, 0);
    }

    gl_bind_buffer(gl_uniform_buffer, 0);

    return gl_get_error() == gl_no_error;
}

bool device_lost(const backend_state *state) {
    const auto *gl = static_cast<gpu_gl *>(state->platform);
    return gl == nullptr || gl->context_lost;
}

std::size_t adapter_total_bytes(const backend_state *state) {
    const auto *gl = static_cast<const gpu_gl *>(state->platform);
    return gl->adapter_total;
}

void fingerprint(const backend_state *state, std::uint64_t *out_hash) {
    const auto *gl = static_cast<const gpu_gl *>(state->platform);

    *out_hash =
        hash(gl->adapter_version, std::strlen(gl->adapter_version), *out_hash);

    *out_hash = hash(gl->adapter_renderer, std::strlen(gl->adapter_renderer),
                     *out_hash);

    *out_hash = hash(&gl->adapter_total, sizeof(gl->adapter_total), *out_hash);
}

} // namespace

const backend backend_ops = {
    mano::inference::gpu::backend_create,
    mano::inference::gpu::backend_destroy,
    mano::inference::gpu::buffer_create,
    mano::inference::gpu::buffer_destroy,
    mano::inference::gpu::buffer_upload,
    mano::inference::gpu::buffer_download,
    mano::inference::gpu::kernel_compile,
    mano::inference::gpu::kernel_destroy,
    mano::inference::gpu::kernel_binary_export,
    mano::inference::gpu::kernel_binary_import,
    mano::inference::gpu::dispatch,
    mano::inference::gpu::device_lost,
    mano::inference::gpu::adapter_total_bytes,
    mano::inference::gpu::fingerprint,
    true,
};
} // namespace mano::inference::gpu
