#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <string_view>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/egl_display_registry.h"
#include "manotete/inference/gpu/gl_api.h"

namespace manotete::inference::gpu {
namespace {
#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

#ifndef PFNEGLGETPLATFORMDISPLAYEXTPROC
typedef EGLDisplay (*PFNEGLGETPLATFORMDISPLAYEXTPROC)(
    EGLenum platform, void *native_display, const EGLint *attrib_list);
#endif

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

struct gl_backend {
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

    static bool make_current(gpu_gl *gl, EGLConfig config, EGLDisplay display,
                             EGLContext context) {
        if (eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) {
            return true;
        }

        const EGLint surface_attribs[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1,
                                          EGL_NONE};

        gl->surface = eglCreatePbufferSurface(display, config, surface_attribs);

        if (gl->surface == EGL_NO_SURFACE) {
            return false;
        }

        return eglMakeCurrent(display, gl->surface, gl->surface, context);
    }

    /// Releases the context, surface and display in reverse acquisition order
    /// and forgets their handles, so a failed init and a normal teardown share
    /// one path.
    static void release_display(gpu_gl *gl) {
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

        egl_display_registry::instance().release(gl->display);
        gl->display = EGL_NO_DISPLAY;
    }

    static bool init_display(gpu_gl *gl) {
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

        if (gl->display == EGL_NO_DISPLAY ||
            !egl_display_registry::instance().acquire(gl->display) ||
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

        gl->context = eglCreateContext(gl->display, config, EGL_NO_CONTEXT,
                                       context_attribs);

        if (gl->context == EGL_NO_CONTEXT ||
            !make_current(gl, config, gl->display, gl->context) ||
            !gl_api::load_procs()) {
            release_display(gl);
            return false;
        }

        return true;
    }

    static bool has_extension(std::string_view name) {
        GLint count = 0;
        gl_api::get_integerv(gl_num_extensions, &count);

        for (GLint i = 0; i < count; ++i) {
            const char *const extension = reinterpret_cast<const char *>(
                gl_api::get_stringi(gl_extensions, static_cast<GLuint>(i)));

            if (extension != nullptr && std::string_view(extension) == name) {
                return true;
            }
        }

        return false;
    }

    static void copy_string(char *target, std::size_t capacity,
                            const GLubyte *source) {
        std::size_t length =
            source != nullptr
                ? std::strlen(reinterpret_cast<const char *>(source))
                : 0;

        if (length >= capacity) {
            length = capacity - 1;
        }

        if (length != 0) {
            std::memcpy(target, source, length);
        }

        target[length] = '\0';
    }

    static void query_adapter(gpu_gl *gl) {
        copy_string(gl->adapter_version, sizeof(gl->adapter_version),
                    gl_api::get_string(gl_version));

        copy_string(gl->adapter_renderer, sizeof(gl->adapter_renderer),
                    gl_api::get_string(gl_renderer));

        if (!has_extension("GL_NVX_gpu_memory_info")) {
            return;
        }

        GLint kilobytes = 0;
        gl_api::get_integerv(gl_dedicated_vidmem_nvx, &kilobytes);

        if (kilobytes > 0) {
            gl->adapter_total = static_cast<std::size_t>(kilobytes) * 1024u;
        }
    }

    static GLuint program_name(void *kernel) {
        return static_cast<GLuint>(std::bit_cast<std::uintptr_t>(kernel));
    }

    static void *kernel_handle(GLuint program) {
        return std::bit_cast<void *>(static_cast<std::uintptr_t>(program));
    }

    static bool ensure_current(gpu_gl *gl) {
        if (gl == nullptr || gl->context == EGL_NO_CONTEXT) {
            return false;
        }

        if (eglGetCurrentContext() == gl->context) {
            return true;
        }

        eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                       EGL_NO_CONTEXT);

        if (eglMakeCurrent(gl->display, gl->surface, gl->surface,
                           gl->context)) {
            return true;
        }

        const EGLint error = eglGetError();

        if (error == EGL_BAD_DISPLAY || error == EGL_BAD_CONTEXT) {
            gl->context_lost = true;
        }

        return false;
    }

    static bool backend_create(backend_state *state) {
        std::unique_ptr<gpu_gl> owned;

        try {
            owned = std::make_unique<gpu_gl>();
        } catch (const std::bad_alloc &) {
            return false;
        }

        gpu_gl *const gl = owned.release();
        state->platform = gl;

        if (!init_display(gl)) {
            backend_destroy(state);
            return false;
        }

        gl_api::gen_vertex_arrays(1, &gl->vao);
        gl_api::bind_vertex_array(gl->vao);
        gl_api::gen_buffers(1, &gl->params);
        gl_api::bind_buffer(gl_uniform_buffer, gl->params);

        gl_api::buffer_storage(gl_uniform_buffer, 64, nullptr,
                               gl_dynamic_storage_bit | gl_map_write_bit);

        gl_api::bind_buffer(gl_uniform_buffer, 0);

        if (gl_api::get_error() != gl_no_error) {
            backend_destroy(state);
            return false;
        }

        query_adapter(gl);
        return true;
    }

    static void backend_destroy(backend_state *state) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (gl == nullptr) {
            return;
        }

        std::unique_ptr<gpu_gl> owned(gl);

        if (ensure_current(gl)) {
            if (gl->params != 0) {
                gl_api::delete_buffers(1, &gl->params);
            }

            if (gl->vao != 0) {
                gl_api::delete_vertex_arrays(1, &gl->vao);
            }
        }

        release_display(gl);

        owned.reset();
        state->platform = nullptr;
    }

    static bool device_lost(const backend_state *state) {
        const auto *gl = static_cast<const gpu_gl *>(state->platform);
        return gl == nullptr || gl->context_lost;
    }

    static std::size_t adapter_total_bytes(const backend_state *state) {
        const auto *gl = static_cast<const gpu_gl *>(state->platform);
        return gl->adapter_total;
    }

    static void fingerprint(const backend_state *state,
                            std::uint64_t *out_hash) {
        const auto *gl = static_cast<const gpu_gl *>(state->platform);

        *out_hash = hash(
            {gl->adapter_version, std::strlen(gl->adapter_version), *out_hash});

        *out_hash = hash({gl->adapter_renderer,
                          std::strlen(gl->adapter_renderer), *out_hash});

        *out_hash =
            hash({&gl->adapter_total, sizeof(gl->adapter_total), *out_hash});
    }

    static bool buffer_create(backend_state *state, buffer *record) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (!ensure_current(gl)) {
            return false;
        }

        std::unique_ptr<gl_buffer> buffer;

        try {
            buffer = std::make_unique<gl_buffer>();
        } catch (const std::bad_alloc &) {
            return false;
        }

        gl_api::gen_buffers(1, &buffer->name);
        gl_api::bind_buffer(gl_shader_storage_buffer, buffer->name);

        gl_api::buffer_storage(gl_shader_storage_buffer,
                               static_cast<GLsizeiptr>(record->bytes), nullptr,
                               gl_dynamic_storage_bit | gl_map_read_bit |
                                   gl_map_write_bit);

        gl_api::bind_buffer(gl_shader_storage_buffer, 0);

        if (gl_api::get_error() != gl_no_error) {
            gl_api::delete_buffers(1, &buffer->name);
            return false;
        }

        record->backend = buffer.release();
        return true;
    }

    static void buffer_destroy(backend_state *state, buffer *record) {
        auto *gl = static_cast<gpu_gl *>(state->platform);
        auto *buffer = static_cast<gl_buffer *>(record->backend);

        if (buffer == nullptr) {
            return;
        }

        std::unique_ptr<gl_buffer> owned(buffer);

        if (ensure_current(gl)) {
            gl_api::delete_buffers(1, &buffer->name);
        }

        owned.reset();
        record->backend = nullptr;
    }

    static bool buffer_upload(backend_state *state, const buffer *record,
                              std::span<const std::byte> data,
                              std::size_t offset) {
        auto *gl = static_cast<gpu_gl *>(state->platform);
        const auto *buffer = static_cast<const gl_buffer *>(record->backend);

        if (!ensure_current(gl) || buffer == nullptr || data.empty()) {
            return false;
        }

        gl_api::bind_buffer(gl_shader_storage_buffer, buffer->name);

        gl_api::buffer_sub_data(
            gl_shader_storage_buffer, static_cast<GLintptr>(offset),
            static_cast<GLsizeiptr>(data.size()), data.data());

        gl_api::bind_buffer(gl_shader_storage_buffer, 0);

        return gl_api::get_error() == gl_no_error;
    }

    static bool buffer_download(backend_state *state, const buffer *record,
                                std::span<std::byte> data, std::size_t offset) {
        auto *gl = static_cast<gpu_gl *>(state->platform);
        const auto *buffer = static_cast<const gl_buffer *>(record->backend);

        if (!ensure_current(gl) || buffer == nullptr || data.empty()) {
            return false;
        }

        const GLintptr aligned_start =
            static_cast<GLintptr>(offset) & ~static_cast<GLintptr>(63);

        const GLsizeiptr length =
            static_cast<GLsizeiptr>(offset -
                                    static_cast<std::size_t>(aligned_start)) +
            static_cast<GLsizeiptr>(data.size());

        gl_api::bind_buffer(gl_shader_storage_buffer, buffer->name);
        gl_api::memory_barrier(gl_buffer_update_barrier_bit);

        void *mapped = gl_api::map_buffer_range(
            gl_shader_storage_buffer, aligned_start, length, gl_map_read_bit);

        if (mapped == nullptr) {
            gl_api::bind_buffer(gl_shader_storage_buffer, 0);
            return false;
        }

        std::memcpy(data.data(),
                    static_cast<const unsigned char *>(mapped) +
                        (offset - static_cast<std::size_t>(aligned_start)),
                    data.size());

        const GLboolean unmapped =
            gl_api::unmap_buffer(gl_shader_storage_buffer);

        gl_api::bind_buffer(gl_shader_storage_buffer, 0);

        return unmapped != 0 && gl_api::get_error() == gl_no_error;
    }

    static bool kernel_compile(backend_state *state, const void *code,
                               std::size_t size, void **out_kernel) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (!ensure_current(gl) || code == nullptr || out_kernel == nullptr) {
            return false;
        }

        GLuint shader = gl_api::create_shader(gl_compute_shader);
        const GLchar *source = static_cast<const GLchar *>(code);
        const GLint length = static_cast<GLint>(size);
        gl_api::shader_source(shader, 1, &source, &length);
        gl_api::compile_shader(shader);

        GLint status = 0;
        gl_api::get_shaderiv(shader, gl_compile_status, &status);

        if (status == 0) {
            gl_api::delete_shader(shader);
            return false;
        }

        GLuint program = gl_api::create_program();
        gl_api::attach_shader(program, shader);
        gl_api::link_program(program);
        gl_api::delete_shader(shader);
        gl_api::get_programiv(program, gl_link_status, &status);

        if (status == 0) {
            gl_api::delete_program(program);
            return false;
        }

        *out_kernel = kernel_handle(program);

        return true;
    }

    static void kernel_destroy(backend_state *state, void *kernel) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (kernel == nullptr || !ensure_current(gl)) {
            return;
        }

        gl_api::delete_program(program_name(kernel));
    }

    static bool kernel_binary_export(backend_state *state, void *kernel,
                                     void **out_data, std::size_t *out_size,
                                     std::uint32_t *out_format) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (kernel == nullptr || out_data == nullptr || out_size == nullptr ||
            out_format == nullptr || !ensure_current(gl)) {
            return false;
        }

        const GLuint program = program_name(kernel);

        GLint formats = 0;
        gl_api::get_programiv(program, gl_num_program_binary_formats, &formats);

        if (formats <= 0) {
            return false;
        }

        GLint length = 0;
        gl_api::get_programiv(program, gl_program_binary_length, &length);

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

        gl_api::get_program_binary(program, static_cast<GLsizei>(length),
                                   &written, &format, blob.get());

        if (written <= 0 || format == 0) {
            return false;
        }

        *out_data = blob.release();
        *out_size = static_cast<std::size_t>(written);
        *out_format = static_cast<std::uint32_t>(format);
        return true;
    }

    static bool kernel_binary_import(backend_state *state, std::uint32_t format,
                                     const void *data, std::size_t size,
                                     void **out_kernel) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (data == nullptr || out_kernel == nullptr) {
            return false;
        }

        if (!ensure_current(gl)) {
            return false;
        }

        GLuint program = gl_api::create_program();

        if (program == 0) {
            return false;
        }

        gl_api::program_binary(program, static_cast<GLenum>(format), data,
                               static_cast<GLsizei>(size));

        GLint status = 0;
        gl_api::get_programiv(program, gl_link_status, &status);

        if (status == 0) {
            gl_api::delete_program(program);
            return false;
        }

        *out_kernel = kernel_handle(program);

        return true;
    }

    static bool dispatch(backend_state *state, void *kernel, std::uint32_t gx,
                         std::uint32_t gy, std::uint32_t gz,
                         const param_block *params, const binding_ref *refs,
                         std::size_t count) {
        auto *gl = static_cast<gpu_gl *>(state->platform);

        if (kernel == nullptr || params == nullptr || !ensure_current(gl)) {
            return false;
        }

        const GLuint program = program_name(kernel);

        gl_api::use_program(program);
        gl_api::bind_buffer(gl_uniform_buffer, gl->params);
        gl_api::buffer_sub_data(gl_uniform_buffer, 0, sizeof(*params), params);
        gl_api::bind_buffer_base(gl_uniform_buffer, 0, gl->params);

        for (std::size_t i = 0; i < count; ++i) {
            const auto *buffer =
                static_cast<const gl_buffer *>(refs[i].buffer->backend);

            gl_api::bind_buffer_base(gl_shader_storage_buffer, refs[i].slot,
                                     buffer->name);
        }

        gl_api::dispatch_compute(gx, gy, gz);

        gl_api::memory_barrier(gl_shader_storage_barrier_bit |
                               gl_buffer_update_barrier_bit);

        for (std::size_t i = 0; i < count; ++i) {
            gl_api::bind_buffer_base(gl_shader_storage_buffer, refs[i].slot, 0);
        }

        gl_api::bind_buffer(gl_uniform_buffer, 0);

        return gl_api::get_error() == gl_no_error;
    }
};
} // namespace

constexpr backend backend_ops = {
    &gl_backend::backend_create,
    &gl_backend::backend_destroy,
    &gl_backend::buffer_create,
    &gl_backend::buffer_destroy,
    &gl_backend::buffer_upload,
    &gl_backend::buffer_download,
    &gl_backend::kernel_compile,
    &gl_backend::kernel_destroy,
    &gl_backend::kernel_binary_export,
    &gl_backend::kernel_binary_import,
    &gl_backend::dispatch,
    &gl_backend::device_lost,
    &gl_backend::adapter_total_bytes,
    &gl_backend::fingerprint,
    true,
};
} // namespace manotete::inference::gpu
