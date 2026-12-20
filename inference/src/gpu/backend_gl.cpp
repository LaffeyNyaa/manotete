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

template <typename Function> bool load_proc(const char *name, Function &slot) {
    // EGL returns an untyped address for a typed function pointer slot; this
    // cast is the external C ABI boundary.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    *reinterpret_cast<void **>(&slot) =
        reinterpret_cast<void *>(eglGetProcAddress(name));

    return slot != nullptr;
}

bool load_procs() {
    gl_api &api = gl_api::instance();

    return load_proc("glCreateShader", api.create_shader) &&
           load_proc("glShaderSource", api.shader_source) &&
           load_proc("glCompileShader", api.compile_shader) &&
           load_proc("glGetShaderiv", api.get_shaderiv) &&
           load_proc("glGetShaderInfoLog", api.get_shader_info_log) &&
           load_proc("glDeleteShader", api.delete_shader) &&
           load_proc("glCreateProgram", api.create_program) &&
           load_proc("glAttachShader", api.attach_shader) &&
           load_proc("glLinkProgram", api.link_program) &&
           load_proc("glGetProgramiv", api.get_programiv) &&
           load_proc("glGetProgramInfoLog", api.get_program_info_log) &&
           load_proc("glDeleteProgram", api.delete_program) &&
           load_proc("glGetProgramBinary", api.get_program_binary) &&
           load_proc("glProgramBinary", api.program_binary) &&
           load_proc("glUseProgram", api.use_program) &&
           load_proc("glGenBuffers", api.gen_buffers) &&
           load_proc("glDeleteBuffers", api.delete_buffers) &&
           load_proc("glBindBuffer", api.bind_buffer) &&
           load_proc("glBufferStorage", api.buffer_storage) &&
           load_proc("glBufferSubData", api.buffer_sub_data) &&
           load_proc("glBindBufferBase", api.bind_buffer_base) &&
           load_proc("glDispatchCompute", api.dispatch_compute) &&
           load_proc("glMemoryBarrier", api.memory_barrier) &&
           load_proc("glMapBufferRange", api.map_buffer_range) &&
           load_proc("glUnmapBuffer", api.unmap_buffer) &&
           load_proc("glGenVertexArrays", api.gen_vertex_arrays) &&
           load_proc("glDeleteVertexArrays", api.delete_vertex_arrays) &&
           load_proc("glBindVertexArray", api.bind_vertex_array) &&
           load_proc("glGetError", api.get_error) &&
           load_proc("glGetIntegerv", api.get_integerv) &&
           load_proc("glGetString", api.get_string) &&
           load_proc("glGetStringi", api.get_stringi);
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

struct display_registry {
    bool acquire(EGLDisplay display) {
        const std::lock_guard<std::mutex> lock(mutex);

        for (std::pair<EGLDisplay, int> &entry : users) {
            if (entry.first != display) {
                continue;
            }

            ++entry.second;
            return true;
        }

        if (!eglInitialize(display, nullptr, nullptr)) {
            return false;
        }

        users.emplace_back(display, 1);
        return true;
    }

    void release(EGLDisplay display) {
        if (display == EGL_NO_DISPLAY) {
            return;
        }

        const std::lock_guard<std::mutex> lock(mutex);

        for (std::size_t i = 0; i < users.size(); ++i) {
            std::pair<EGLDisplay, int> &entry = users[i];

            if (entry.first != display) {
                continue;
            }

            if (--entry.second != 0) {
                return;
            }

            users.erase(users.begin() + static_cast<std::ptrdiff_t>(i));

            eglTerminate(display);
            return;
        }
    }

    std::mutex mutex;
    std::vector<std::pair<EGLDisplay, int>> users;
};

display_registry &displays() {
    static display_registry instance;
    return instance;
}

/// Releases the context, surface and display in reverse acquisition order and
/// forgets their handles, so a failed init and a normal teardown share one
/// path.
void release_display(gpu_gl *gl) {
    if (gl->display == EGL_NO_DISPLAY) {
        return;
    }

    if (gl->context != EGL_NO_CONTEXT) {
        eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                       EGL_NO_CONTEXT);

        eglDestroyContext(gl->display, gl->context);
        gl->context = EGL_NO_CONTEXT;
    }

    if (gl->surface != EGL_NO_SURFACE) {
        eglDestroySurface(gl->display, gl->surface);
        gl->surface = EGL_NO_SURFACE;
    }

    displays().release(gl->display);
    gl->display = EGL_NO_DISPLAY;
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
        release_display(gl);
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
            release_display(gl);
            return false;
        }
    }

    gl->context =
        eglCreateContext(gl->display, config, EGL_NO_CONTEXT, context_attribs);

    if (gl->context == EGL_NO_CONTEXT ||
        !make_current(gl, config, gl->display, gl->context) || !load_procs()) {
        release_display(gl);
        return false;
    }

    return true;
}

bool has_extension(std::string_view name) {
    gl_api &api = gl_api::instance();
    GLint count = 0;
    api.get_integerv(gl_num_extensions, &count);

    for (GLint i = 0; i < count; ++i) {
        const char *const extension = reinterpret_cast<const char *>(
            api.get_stringi(gl_extensions, static_cast<GLuint>(i)));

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
    gl_api &api = gl_api::instance();

    copy_string(gl->adapter_version, sizeof(gl->adapter_version),
                api.get_string(gl_version));

    copy_string(gl->adapter_renderer, sizeof(gl->adapter_renderer),
                api.get_string(gl_renderer));

    if (!has_extension("GL_NVX_gpu_memory_info")) {
        return;
    }

    GLint kilobytes = 0;
    api.get_integerv(gl_dedicated_vidmem_nvx, &kilobytes);

    if (kilobytes > 0) {
        gl->adapter_total = static_cast<std::size_t>(kilobytes) * 1024u;
    }
}
} // namespace

gl_api &gl_api::instance() {
    static gl_api api;
    return api;
}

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

    gl_api &api = gl_api::instance();

    api.gen_vertex_arrays(1, &gl->vao);
    api.bind_vertex_array(gl->vao);
    api.gen_buffers(1, &gl->params);
    api.bind_buffer(gl_uniform_buffer, gl->params);

    api.buffer_storage(gl_uniform_buffer, 64, nullptr,
                       gl_dynamic_storage_bit | gl_map_write_bit);

    api.bind_buffer(gl_uniform_buffer, 0);

    if (api.get_error() != gl_no_error) {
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

    gl_api &api = gl_api::instance();

    if (gl_ensure_current(gl)) {
        if (gl->params != 0) {
            api.delete_buffers(1, &gl->params);
        }

        if (gl->vao != 0) {
            api.delete_vertex_arrays(1, &gl->vao);
        }
    }

    release_display(gl);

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
