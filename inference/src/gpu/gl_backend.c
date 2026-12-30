#include "manotete/inference/gpu/gl_backend.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/egl_display_registry.h"
#include "manotete/inference/gpu/gl_api.h"

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

#ifndef PFNEGLGETPLATFORMDISPLAYEXTPROC
typedef EGLDisplay (*PFNEGLGETPLATFORMDISPLAYEXTPROC)(
    EGLenum platform, void *native_display, const EGLint *attrib_list);
#endif

#define MANO_INFER_GL_COMPUTE_SHADER 0x91B9U
#define MANO_INFER_GL_COMPILE_STATUS 0x8B81U
#define MANO_INFER_GL_LINK_STATUS 0x8B82U
#define MANO_INFER_GL_SHADER_STORAGE_BUFFER 0x90D2U
#define MANO_INFER_GL_UNIFORM_BUFFER 0x8A11U
#define MANO_INFER_GL_DYNAMIC_STORAGE_BIT 0x0100U
#define MANO_INFER_GL_MAP_READ_BIT 0x0001U
#define MANO_INFER_GL_MAP_WRITE_BIT 0x0002U
#define MANO_INFER_GL_SHADER_STORAGE_BARRIER_BIT 0x2000U
#define MANO_INFER_GL_BUFFER_UPDATE_BARRIER_BIT 0x0200U
#define MANO_INFER_GL_NUM_EXTENSIONS 0x821DU
#define MANO_INFER_GL_EXTENSIONS 0x1F03U
#define MANO_INFER_GL_VERSION 0x1F02U
#define MANO_INFER_GL_RENDERER 0x1F01U
#define MANO_INFER_GL_PROGRAM_BINARY_LENGTH 0x8741U
#define MANO_INFER_GL_NUM_PROGRAM_BINARY_FORMATS 0x87FEU
#define MANO_INFER_GL_DEDICATED_VIDMEM_NVX 0x9047U
#define MANO_INFER_GL_NO_ERROR 0U

struct mano_infer_gl_buffer {
    mano_infer_gl_uint_t name;
};

struct mano_infer_gl_backend {
    EGLDisplay display;
    EGLContext context;
    EGLSurface surface;
    mano_infer_gl_uint_t vao;
    mano_infer_gl_uint_t params;
    bool context_lost;
    size_t adapter_total;
    char adapter_version[128];
    char adapter_renderer[160];
};

static bool gl_make_current(struct mano_infer_gl_backend *gl, EGLConfig config,
                            EGLDisplay display, EGLContext context) {
    if (eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context) ==
        EGL_TRUE) {
        return true;
    }

    const EGLint surface_attribs[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};

    gl->surface = eglCreatePbufferSurface(display, config, surface_attribs);

    if (gl->surface == EGL_NO_SURFACE) {
        return false;
    }

    return eglMakeCurrent(display, gl->surface, gl->surface, context) ==
           EGL_TRUE;
}

static void gl_release_display(struct mano_infer_gl_backend *gl) {
    if (gl->display == EGL_NO_DISPLAY) {
        return;
    }

    if (gl->context != EGL_NO_CONTEXT) {
        (void)eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                             EGL_NO_CONTEXT);

        (void)eglDestroyContext(gl->display, gl->context);
        gl->context = EGL_NO_CONTEXT;
    }

    if (gl->surface != EGL_NO_SURFACE) {
        (void)eglDestroySurface(gl->display, gl->surface);
        gl->surface = EGL_NO_SURFACE;
    }

    mano_infer_egl_display_registry_release(
        mano_infer_egl_display_registry_instance(), gl->display);

    gl->display = EGL_NO_DISPLAY;
}

static bool gl_init_display(struct mano_infer_gl_backend *gl) {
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

    PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress(
            "eglGetPlatformDisplayEXT");

    if (get_platform_display != NULL) {
        gl->display = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA,
                                           EGL_DEFAULT_DISPLAY, NULL);
    }

    if (gl->display == EGL_NO_DISPLAY) {
        gl->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    }

    if (gl->display == EGL_NO_DISPLAY ||
        !mano_infer_egl_display_registry_acquire(
            mano_infer_egl_display_registry_instance(), gl->display) ||
        eglBindAPI(EGL_OPENGL_API) != EGL_TRUE) {
        gl_release_display(gl);
        return false;
    }

    EGLConfig config = NULL;
    EGLint count = 0;

    if (eglChooseConfig(gl->display, config_attribs, &config, 1, &count) !=
            EGL_TRUE ||
        count != 1) {
        config = NULL;
        count = 0;

        if (eglChooseConfig(gl->display, fallback_attribs, &config, 1,
                            &count) != EGL_TRUE ||
            count != 1) {
            gl_release_display(gl);
            return false;
        }
    }

    gl->context =
        eglCreateContext(gl->display, config, EGL_NO_CONTEXT, context_attribs);

    if (gl->context == EGL_NO_CONTEXT ||
        !gl_make_current(gl, config, gl->display, gl->context) ||
        !mano_infer_gl_api_load_procs()) {
        gl_release_display(gl);
        return false;
    }

    return true;
}

static bool gl_has_extension(const char *name) {
    mano_infer_gl_int_t count = 0;
    mano_infer_gl_api_get_integerv(MANO_INFER_GL_NUM_EXTENSIONS, &count);

    for (mano_infer_gl_int_t i = 0; i < count; ++i) {
        const char *extension = (const char *)mano_infer_gl_api_get_stringi(
            MANO_INFER_GL_EXTENSIONS, (mano_infer_gl_uint_t)i);

        if (extension != NULL && strcmp(extension, name) == 0) {
            return true;
        }
    }

    return false;
}

static void gl_copy_string(char *target, size_t capacity,
                           const mano_infer_gl_ubyte_t *source) {
    size_t length = source != NULL ? strlen((const char *)source) : 0U;

    if (length >= capacity) {
        length = capacity - 1U;
    }

    if (length != 0U) {
        memcpy(target, source, length);
    }

    target[length] = '\0';
}

static void gl_query_adapter(struct mano_infer_gl_backend *gl) {
    gl_copy_string(gl->adapter_version, sizeof(gl->adapter_version),
                   mano_infer_gl_api_get_string(MANO_INFER_GL_VERSION));

    gl_copy_string(gl->adapter_renderer, sizeof(gl->adapter_renderer),
                   mano_infer_gl_api_get_string(MANO_INFER_GL_RENDERER));

    if (!gl_has_extension("GL_NVX_gpu_memory_info")) {
        return;
    }

    mano_infer_gl_int_t kilobytes = 0;

    mano_infer_gl_api_get_integerv(MANO_INFER_GL_DEDICATED_VIDMEM_NVX,
                                   &kilobytes);

    if (kilobytes > 0) {
        gl->adapter_total = (size_t)kilobytes * 1024U;
    }
}

static void *gl_kernel_handle(mano_infer_gl_uint_t program) {
    return (void *)(uintptr_t)program;
}

static mano_infer_gl_uint_t gl_program_name(void *kernel) {
    return (mano_infer_gl_uint_t)(uintptr_t)kernel;
}

static bool gl_ensure_current(struct mano_infer_gl_backend *gl) {
    if (gl == NULL || gl->context == EGL_NO_CONTEXT) {
        return false;
    }

    if (eglGetCurrentContext() == gl->context) {
        return true;
    }

    (void)eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                         EGL_NO_CONTEXT);

    if (eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                       gl->context) == EGL_TRUE) {
        return true;
    }

    if (eglMakeCurrent(gl->display, gl->surface, gl->surface, gl->context) ==
        EGL_TRUE) {
        return true;
    }

    const EGLint error = eglGetError();

    if (error == EGL_BAD_DISPLAY || error == EGL_BAD_CONTEXT) {
        gl->context_lost = true;
    }

    return false;
}

bool mano_infer_gl_backend_create(mano_infer_backend_state_t *state) {
    if (state == NULL) {
        return false;
    }

    struct mano_infer_gl_backend *gl = calloc(1U, sizeof(*gl));

    if (gl == NULL) {
        return false;
    }

    gl->display = EGL_NO_DISPLAY;
    gl->context = EGL_NO_CONTEXT;
    gl->surface = EGL_NO_SURFACE;
    state->platform = gl;

    if (!gl_init_display(gl)) {
        mano_infer_gl_backend_destroy(state);
        return false;
    }

    mano_infer_gl_api_gen_vertex_arrays(1, &gl->vao);
    mano_infer_gl_api_bind_vertex_array(gl->vao);
    mano_infer_gl_api_gen_buffers(1, &gl->params);
    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_UNIFORM_BUFFER, gl->params);

    mano_infer_gl_api_buffer_storage(MANO_INFER_GL_UNIFORM_BUFFER, 64, NULL,
                                     MANO_INFER_GL_DYNAMIC_STORAGE_BIT |
                                         MANO_INFER_GL_MAP_WRITE_BIT);

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_UNIFORM_BUFFER, 0);

    if (mano_infer_gl_api_get_error() != MANO_INFER_GL_NO_ERROR) {
        mano_infer_gl_backend_destroy(state);
        return false;
    }

    gl_query_adapter(gl);
    return true;
}

void mano_infer_gl_backend_destroy(mano_infer_backend_state_t *state) {
    if (state == NULL) {
        return;
    }

    struct mano_infer_gl_backend *gl = state->platform;

    if (gl == NULL) {
        return;
    }

    if (gl_ensure_current(gl)) {
        if (gl->params != 0U) {
            mano_infer_gl_api_delete_buffers(1, &gl->params);
        }

        if (gl->vao != 0U) {
            mano_infer_gl_api_delete_vertex_arrays(1, &gl->vao);
        }
    }

    gl_release_display(gl);
    free(gl);
    state->platform = NULL;
}

bool mano_infer_gl_backend_device_lost(
    const mano_infer_backend_state_t *state) {
    if (state == NULL || state->platform == NULL) {
        return true;
    }

    const struct mano_infer_gl_backend *gl = state->platform;
    return gl->context_lost;
}

size_t mano_infer_gl_backend_adapter_total_bytes(
    const mano_infer_backend_state_t *state) {
    if (state == NULL || state->platform == NULL) {
        return 0U;
    }

    const struct mano_infer_gl_backend *gl = state->platform;
    return gl->adapter_total;
}

void mano_infer_gl_backend_fingerprint(const mano_infer_backend_state_t *state,
                                       uint64_t *out_hash) {
    if (state == NULL || state->platform == NULL || out_hash == NULL) {
        return;
    }

    const struct mano_infer_gl_backend *gl = state->platform;

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        gl->adapter_version, strlen(gl->adapter_version), *out_hash});

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        gl->adapter_renderer, strlen(gl->adapter_renderer), *out_hash});

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        &gl->adapter_total, sizeof(gl->adapter_total), *out_hash});
}

bool mano_infer_gl_backend_buffer_create(mano_infer_backend_state_t *state,
                                         mano_infer_buffer_t *record) {
    if (state == NULL || record == NULL ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    struct mano_infer_gl_buffer *buffer = calloc(1U, sizeof(*buffer));

    if (buffer == NULL) {
        return false;
    }

    mano_infer_gl_api_gen_buffers(1, &buffer->name);

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER,
                                  buffer->name);

    mano_infer_gl_api_buffer_storage(
        MANO_INFER_GL_SHADER_STORAGE_BUFFER,
        (mano_infer_gl_sizeiptr_t)record->bytes, NULL,
        MANO_INFER_GL_DYNAMIC_STORAGE_BIT | MANO_INFER_GL_MAP_READ_BIT |
            MANO_INFER_GL_MAP_WRITE_BIT);

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER, 0);

    if (mano_infer_gl_api_get_error() != MANO_INFER_GL_NO_ERROR) {
        mano_infer_gl_api_delete_buffers(1, &buffer->name);
        free(buffer);
        return false;
    }

    record->backend = buffer;
    return true;
}

void mano_infer_gl_backend_buffer_destroy(mano_infer_backend_state_t *state,
                                          mano_infer_buffer_t *record) {
    if (state == NULL || record == NULL) {
        return;
    }

    struct mano_infer_gl_buffer *buffer = record->backend;

    if (buffer == NULL) {
        return;
    }

    if (gl_ensure_current(state->platform)) {
        mano_infer_gl_api_delete_buffers(1, &buffer->name);
    }

    free(buffer);
    record->backend = NULL;
}

bool mano_infer_gl_backend_buffer_upload(mano_infer_backend_state_t *state,
                                         const mano_infer_buffer_t *record,
                                         const uint8_t *data, size_t size,
                                         size_t offset) {
    if (state == NULL || record == NULL || data == NULL || size == 0U ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    const struct mano_infer_gl_buffer *buffer = record->backend;

    if (buffer == NULL) {
        return false;
    }

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER,
                                  buffer->name);

    mano_infer_gl_api_buffer_sub_data(MANO_INFER_GL_SHADER_STORAGE_BUFFER,
                                      (mano_infer_gl_intptr_t)offset,
                                      (mano_infer_gl_sizeiptr_t)size, data);

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER, 0);
    return mano_infer_gl_api_get_error() == MANO_INFER_GL_NO_ERROR;
}

bool mano_infer_gl_backend_buffer_download(mano_infer_backend_state_t *state,
                                           const mano_infer_buffer_t *record,
                                           uint8_t *data, size_t size,
                                           size_t offset) {
    if (state == NULL || record == NULL || data == NULL || size == 0U ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    const struct mano_infer_gl_buffer *buffer = record->backend;

    if (buffer == NULL) {
        return false;
    }

    const mano_infer_gl_intptr_t aligned_start =
        (mano_infer_gl_intptr_t)offset & ~(mano_infer_gl_intptr_t)63;

    const mano_infer_gl_sizeiptr_t length =
        (mano_infer_gl_sizeiptr_t)(offset - (size_t)aligned_start) +
        (mano_infer_gl_sizeiptr_t)size;

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER,
                                  buffer->name);

    mano_infer_gl_api_memory_barrier(MANO_INFER_GL_BUFFER_UPDATE_BARRIER_BIT);

    void *mapped = mano_infer_gl_api_map_buffer_range(
        MANO_INFER_GL_SHADER_STORAGE_BUFFER, aligned_start, length,
        MANO_INFER_GL_MAP_READ_BIT);

    if (mapped == NULL) {
        mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER, 0);
        return false;
    }

    memcpy(data, (const uint8_t *)mapped + (offset - (size_t)aligned_start),
           size);

    const mano_infer_gl_boolean_t unmapped =
        mano_infer_gl_api_unmap_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER);

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_SHADER_STORAGE_BUFFER, 0);

    return unmapped != 0 &&
           mano_infer_gl_api_get_error() == MANO_INFER_GL_NO_ERROR;
}

bool mano_infer_gl_backend_kernel_compile(mano_infer_backend_state_t *state,
                                          const void *code, size_t size,
                                          void **out_kernel) {
    if (state == NULL || code == NULL || out_kernel == NULL ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    const mano_infer_gl_uint_t shader =
        mano_infer_gl_api_create_shader(MANO_INFER_GL_COMPUTE_SHADER);

    const char *source = code;
    const mano_infer_gl_int_t length = (mano_infer_gl_int_t)size;

    mano_infer_gl_api_shader_source(shader, 1, &source, &length);
    mano_infer_gl_api_compile_shader(shader);

    mano_infer_gl_int_t status = 0;

    mano_infer_gl_api_get_shaderiv(shader, MANO_INFER_GL_COMPILE_STATUS,
                                   &status);

    if (status == 0) {
        mano_infer_gl_api_delete_shader(shader);
        return false;
    }

    const mano_infer_gl_uint_t program = mano_infer_gl_api_create_program();
    mano_infer_gl_api_attach_shader(program, shader);
    mano_infer_gl_api_link_program(program);
    mano_infer_gl_api_delete_shader(shader);

    mano_infer_gl_api_get_programiv(program, MANO_INFER_GL_LINK_STATUS,
                                    &status);

    if (status == 0) {
        mano_infer_gl_api_delete_program(program);
        return false;
    }

    *out_kernel = gl_kernel_handle(program);
    return true;
}

void mano_infer_gl_backend_kernel_destroy(mano_infer_backend_state_t *state,
                                          void *kernel) {
    if (state == NULL || kernel == NULL ||
        !gl_ensure_current(state->platform)) {
        return;
    }

    mano_infer_gl_api_delete_program(gl_program_name(kernel));
}

bool mano_infer_gl_backend_kernel_binary_export(
    mano_infer_backend_state_t *state, void *kernel, void **out_data,
    size_t *out_size, uint32_t *out_format) {
    if (state == NULL || kernel == NULL || out_data == NULL ||
        out_size == NULL || out_format == NULL ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    const mano_infer_gl_uint_t program = gl_program_name(kernel);
    mano_infer_gl_int_t formats = 0;

    mano_infer_gl_api_get_programiv(
        program, MANO_INFER_GL_NUM_PROGRAM_BINARY_FORMATS, &formats);

    if (formats <= 0) {
        return false;
    }

    mano_infer_gl_int_t length = 0;

    mano_infer_gl_api_get_programiv(
        program, MANO_INFER_GL_PROGRAM_BINARY_LENGTH, &length);

    if (length <= 0) {
        return false;
    }

    uint8_t *blob = malloc((size_t)length);

    if (blob == NULL) {
        return false;
    }

    mano_infer_gl_enum_t format = 0;
    mano_infer_gl_sizei_t written = 0;

    mano_infer_gl_api_get_program_binary(program, (mano_infer_gl_sizei_t)length,
                                         &written, &format, blob);

    if (written <= 0 || format == 0U) {
        free(blob);
        return false;
    }

    *out_data = blob;
    *out_size = (size_t)written;
    *out_format = (uint32_t)format;
    return true;
}

bool mano_infer_gl_backend_kernel_binary_import(
    mano_infer_backend_state_t *state, uint32_t format, const void *data,
    size_t size, void **out_kernel) {
    if (state == NULL || data == NULL || out_kernel == NULL ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    const mano_infer_gl_uint_t program = mano_infer_gl_api_create_program();

    if (program == 0U) {
        return false;
    }

    mano_infer_gl_api_program_binary(program, (mano_infer_gl_enum_t)format,
                                     data, (mano_infer_gl_sizei_t)size);

    mano_infer_gl_int_t status = 0;

    mano_infer_gl_api_get_programiv(program, MANO_INFER_GL_LINK_STATUS,
                                    &status);

    if (status == 0) {
        mano_infer_gl_api_delete_program(program);
        return false;
    }

    *out_kernel = gl_kernel_handle(program);
    return true;
}

bool mano_infer_gl_backend_dispatch(mano_infer_backend_state_t *state,
                                    void *kernel, uint32_t gx, uint32_t gy,
                                    uint32_t gz,
                                    const mano_param_block_t *params,
                                    const mano_infer_binding_ref_t *bindings,
                                    size_t binding_count) {
    if (state == NULL || kernel == NULL || params == NULL ||
        !gl_ensure_current(state->platform)) {
        return false;
    }

    struct mano_infer_gl_backend *gl = state->platform;

    mano_infer_gl_api_use_program(gl_program_name(kernel));
    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_UNIFORM_BUFFER, gl->params);

    mano_infer_gl_api_buffer_sub_data(MANO_INFER_GL_UNIFORM_BUFFER, 0,
                                      (mano_infer_gl_sizeiptr_t)sizeof(*params),
                                      params);

    mano_infer_gl_api_bind_buffer_base(MANO_INFER_GL_UNIFORM_BUFFER, 0U,
                                       gl->params);

    for (size_t i = 0U; i < binding_count; ++i) {
        const struct mano_infer_gl_buffer *buffer = bindings[i].buffer->backend;

        mano_infer_gl_api_bind_buffer_base(MANO_INFER_GL_SHADER_STORAGE_BUFFER,
                                           bindings[i].slot, buffer->name);
    }

    mano_infer_gl_api_dispatch_compute(gx, gy, gz);

    mano_infer_gl_api_memory_barrier(MANO_INFER_GL_SHADER_STORAGE_BARRIER_BIT |
                                     MANO_INFER_GL_BUFFER_UPDATE_BARRIER_BIT);

    for (size_t i = 0U; i < binding_count; ++i) {
        mano_infer_gl_api_bind_buffer_base(MANO_INFER_GL_SHADER_STORAGE_BUFFER,
                                           bindings[i].slot, 0U);
    }

    mano_infer_gl_api_bind_buffer(MANO_INFER_GL_UNIFORM_BUFFER, 0U);
    return mano_infer_gl_api_get_error() == MANO_INFER_GL_NO_ERROR;
}
