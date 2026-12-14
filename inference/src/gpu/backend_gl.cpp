#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string_view>
#include <utility>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "manotete/inference/gpu/backend_gl_state.h"

namespace manotete::inference::gpu {
namespace {
#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

#ifndef PFNEGLGETPLATFORMDISPLAYEXTPROC
typedef EGLDisplay (*PFNEGLGETPLATFORMDISPLAYEXTPROC)(
    EGLenum platform, void *native_display, const EGLint *attrib_list);
#endif

bool load_procs() {
    struct gl_proc {
        const char *name;
        void **target;
    };

    static constexpr gl_proc procs[] = {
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
    static constexpr EGLint config_attribs[] = {EGL_SURFACE_TYPE,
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

    static constexpr EGLint fallback_attribs[] = {EGL_RENDERABLE_TYPE,
                                                  EGL_OPENGL_BIT, EGL_NONE};

    static constexpr EGLint context_attribs[] = {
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

bool has_extension(std::string_view name) {
    GLint count = 0;
    gl_get_integerv(gl_num_extensions, &count);

    for (GLint i = 0; i < count; ++i) {
        const char *const extension = reinterpret_cast<const char *>(
            gl_get_stringi(gl_extensions, static_cast<GLuint>(i)));

        if (extension != nullptr && std::string_view(extension) == name) {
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
} // namespace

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

bool gl_ensure_current(gpu_gl *gl) {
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

bool gl_backend_create(backend_state *state) {
    std::unique_ptr<gpu_gl> owned;

    try {
        owned = std::make_unique<gpu_gl>();
    } catch (const std::bad_alloc &) {
        return false;
    }

    gpu_gl *const gl = owned.release();
    state->platform = gl;

    if (!init_display(gl)) {
        gl_backend_destroy(state);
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
        gl_backend_destroy(state);
        return false;
    }

    query_adapter(gl);
    return true;
}

void gl_backend_destroy(backend_state *state) {
    auto *gl = static_cast<gpu_gl *>(state->platform);

    if (gl == nullptr) {
        return;
    }

    std::unique_ptr<gpu_gl> owned(gl);

    if (gl_ensure_current(gl)) {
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

    owned.reset();
    state->platform = nullptr;
}

bool gl_device_lost(const backend_state *state) {
    const auto *gl = static_cast<const gpu_gl *>(state->platform);
    return gl == nullptr || gl->context_lost;
}

std::size_t gl_adapter_total_bytes(const backend_state *state) {
    const auto *gl = static_cast<const gpu_gl *>(state->platform);
    return gl->adapter_total;
}

void gl_fingerprint(const backend_state *state, std::uint64_t *out_hash) {
    const auto *gl = static_cast<const gpu_gl *>(state->platform);

    *out_hash = hash(
        {gl->adapter_version, std::strlen(gl->adapter_version), *out_hash});

    *out_hash = hash(
        {gl->adapter_renderer, std::strlen(gl->adapter_renderer), *out_hash});

    *out_hash =
        hash({&gl->adapter_total, sizeof(gl->adapter_total), *out_hash});
}

constexpr backend backend_ops = {
    gl_backend_create,       gl_backend_destroy, gl_buffer_create,
    gl_buffer_destroy,       gl_buffer_upload,   gl_buffer_download,
    gl_kernel_compile,       gl_kernel_destroy,  gl_kernel_binary_export,
    gl_kernel_binary_import, gl_dispatch,        gl_device_lost,
    gl_adapter_total_bytes,  gl_fingerprint,     true,
};
} // namespace manotete::inference::gpu
