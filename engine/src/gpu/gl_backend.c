#include "manotete/engine/gpu/gl_backend.h"

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_api_types.h"
#include "manotete/engine/gpu/gl_backend.h"
#include "manotete/engine/gpu/gl_capture.h"
#include "manotete/engine/gpu/gl_capture_types.h"
#include "manotete/engine/gpu/gl_function_loader.h"
#include "manotete/engine/gpu/gl_program_cache.h"
#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/gpu/shader_cache.h"

#include "locales_embedded.h"
#include "shaders_embedded.h"

#define MANO_GL_UNIFORM_BLOCK_NONE 0xFFFFFFFFU
#define MANO_GL_FRAGMENT_VALUE_COUNT 28U

static const float CLEAR_COLOR[4] = {0.086F, 0.071F, 0.122F, 1.0F};

static const mano_vertex_t WARMUP_VERTICES[4] = {
    {.x = 0.0F,
     .y = 0.0F,
     .u = 0.0F,
     .v = 0.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
    {.x = 800.0F,
     .y = 0.0F,
     .u = 1.0F,
     .v = 0.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
    {.x = 800.0F,
     .y = 600.0F,
     .u = 1.0F,
     .v = 1.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
    {.x = 0.0F,
     .y = 600.0F,
     .u = 0.0F,
     .v = 1.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
};

static const uint32_t WARMUP_INDICES[6] = {0U, 1U, 2U, 0U, 2U, 3U};

// The GL backend state; `backend.c` only ever holds a `void *` to it.
typedef struct {
    mano_gl_api_t api;
    SDL_Window *window;

    int max_texture_size;

    int pixel_height;

    mano_gl_capture_surface_t *capture;

    float fragment_values[MANO_GL_FRAGMENT_VALUE_COUNT];

    bool text_mode;

    bool crossfade;

    uint32_t vertex_array;
    uint32_t vertex_buffer;
    uint32_t index_buffer;
    uint32_t vertex_uniforms;
    uint32_t fragment_uniforms;

    uint32_t shader_program;
    mano_pipeline_t active_pipeline;
    bool active_pipeline_set;

    mano_gl_program_cache_t *cache;
} mano_gl_backend_t;

// Offsets into the 56-byte vertex layout are passed to GL as byte addresses
// relative to the start of the bound buffer; integer-to-pointer conversion is
// the GL client-state ABI.
static const void *buffer_offset(uintptr_t bytes) {
    return (const void *)bytes;
}

static uint32_t internal_format(mano_texture_format_t format) {
    return format == MANO_TEXTURE_FORMAT_R8 ? MANO_GL_R8 : MANO_GL_RGBA8;
}

static uint32_t pixel_format(mano_texture_format_t format) {
    return format == MANO_TEXTURE_FORMAT_R8 ? MANO_GL_RED : MANO_GL_RGBA;
}

static void log_upload_failed(uint32_t width, uint32_t height, uint32_t error) {
    mano_log_message_args(
        MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logGlTextureUploadFailed,
        (unsigned int)width, (unsigned int)height, (unsigned int)error);
}

static void log_update_failed(int width, int height, uint32_t error) {
    mano_log_message_args(
        MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logGlTextureUpdateFailed,
        (unsigned int)width, (unsigned int)height, (unsigned int)error);
}

static void log_gl_info(const mano_gl_backend_t *backend) {
    const char *version = backend->api.get_string(MANO_GL_VERSION);
    const char *renderer = backend->api.get_string(MANO_GL_RENDERER_NAME);

    // The template ends in %d, so the limit travels as an int; a NULL driver
    // string is logged as empty because %s does not accept NULL.
    mano_log_message_args(MANO_LOG_LEVEL_INFO, mano_i18n_embedded_key_logGlInfo,
                          version != NULL ? version : "",
                          renderer != NULL ? renderer : "",
                          backend->max_texture_size);
}

static bool create_geometry(mano_gl_backend_t *backend) {
    mano_gl_api_t *api = &backend->api;
    const int stride = (int)sizeof(mano_vertex_t);

    api->gen_vertex_arrays(1, &backend->vertex_array);
    api->bind_vertex_array(backend->vertex_array);

    api->gen_buffers(1, &backend->vertex_buffer);
    api->gen_buffers(1, &backend->index_buffer);

    if (backend->vertex_buffer == 0U || backend->index_buffer == 0U) {
        mano_log_message(MANO_LOG_LEVEL_ERROR,
                         mano_i18n_embedded_key_logGlUiBuffersFailed);

        if (backend->vertex_buffer != 0U) {
            api->delete_buffers(1, &backend->vertex_buffer);
            backend->vertex_buffer = 0U;
        }

        if (backend->index_buffer != 0U) {
            api->delete_buffers(1, &backend->index_buffer);
            backend->index_buffer = 0U;
        }

        return false;
    }

    api->bind_buffer(MANO_GL_ARRAY_BUFFER, backend->vertex_buffer);

    api->vertex_attrib_pointer(0U, 2, MANO_GL_FLOAT_TYPE,
                               (unsigned char)MANO_GL_FALSE_VALUE, stride,
                               NULL);

    api->vertex_attrib_pointer(1U, 2, MANO_GL_FLOAT_TYPE,
                               (unsigned char)MANO_GL_FALSE_VALUE, stride,
                               buffer_offset(8U));

    api->vertex_attrib_pointer(2U, 4, MANO_GL_UNSIGNED_BYTE,
                               (unsigned char)MANO_GL_TRUE_VALUE, stride,
                               buffer_offset(16U));

    api->vertex_attrib_pointer(3U, 4, MANO_GL_FLOAT_TYPE,
                               (unsigned char)MANO_GL_FALSE_VALUE, stride,
                               buffer_offset(20U));

    api->vertex_attrib_pointer(4U, 4, MANO_GL_FLOAT_TYPE,
                               (unsigned char)MANO_GL_FALSE_VALUE, stride,
                               buffer_offset(36U));

    api->vertex_attrib_pointer(5U, 1, MANO_GL_FLOAT_TYPE,
                               (unsigned char)MANO_GL_FALSE_VALUE, stride,
                               buffer_offset(52U));

    api->enable_vertex_attrib_array(0U);
    api->enable_vertex_attrib_array(1U);
    api->enable_vertex_attrib_array(2U);
    api->enable_vertex_attrib_array(3U);
    api->enable_vertex_attrib_array(4U);
    api->enable_vertex_attrib_array(5U);
    api->bind_buffer(MANO_GL_ELEMENT_ARRAY_BUFFER, backend->index_buffer);
    return true;
}

static bool create_uniform_blocks(mano_gl_backend_t *backend) {
    mano_gl_api_t *api = &backend->api;

    api->gen_buffers(1, &backend->vertex_uniforms);
    api->gen_buffers(1, &backend->fragment_uniforms);

    if (backend->vertex_uniforms == 0U || backend->fragment_uniforms == 0U) {
        mano_log_message(MANO_LOG_LEVEL_ERROR,
                         mano_i18n_embedded_key_logUniformBuffersFailed);

        if (backend->vertex_uniforms != 0U) {
            api->delete_buffers(1, &backend->vertex_uniforms);
            backend->vertex_uniforms = 0U;
        }

        if (backend->fragment_uniforms != 0U) {
            api->delete_buffers(1, &backend->fragment_uniforms);
            backend->fragment_uniforms = 0U;
        }

        return false;
    }

    api->bind_buffer_base(MANO_GL_UNIFORM_BUFFER, 0U, backend->vertex_uniforms);

    api->bind_buffer_base(MANO_GL_UNIFORM_BUFFER, 1U,
                          backend->fragment_uniforms);

    return true;
}

static void upload_fragment_uniforms(mano_gl_backend_t *backend) {
    mano_gl_api_t *api = &backend->api;

    api->bind_buffer(MANO_GL_UNIFORM_BUFFER, backend->fragment_uniforms);

    api->buffer_data(MANO_GL_UNIFORM_BUFFER,
                     (ptrdiff_t)sizeof(backend->fragment_values),
                     backend->fragment_values, MANO_GL_STREAM_DRAW);
}

static bool compile_programs(mano_gl_backend_t *backend) {
    mano_gl_api_t *api = &backend->api;

    const mano_gl_shader_sources_t sources = {
        .vertex_text = mano_engine_shaders_ui_vert.data,
        .vertex_size = mano_engine_shaders_ui_vert.size,
        .fragment_text = mano_engine_shaders_ui_frag.data,
        .fragment_size = mano_engine_shaders_ui_frag.size,
    };

    backend->shader_program = mano_gl_program_create(api, sources);

    if (backend->shader_program == 0U) {
        mano_log_message(MANO_LOG_LEVEL_ERROR,
                         mano_i18n_embedded_key_logGlUiProgramFailed);

        return false;
    }

    uint32_t index = api->get_uniform_block_index(backend->shader_program,
                                                  "mano_vertex_data");

    if (index != MANO_GL_UNIFORM_BLOCK_NONE) {
        api->uniform_block_binding(backend->shader_program, index, 0U);
    }

    index = api->get_uniform_block_index(backend->shader_program,
                                         "mano_fragment_data");

    if (index != MANO_GL_UNIFORM_BLOCK_NONE) {
        api->uniform_block_binding(backend->shader_program, index, 1U);
    }

    return true;
}

static mano_status_t cache_load(mano_gl_backend_t *backend) {
    if (backend->cache == NULL) {
        return MANO_ERR_NOT_FOUND;
    }

    const mano_gl_program_cache_load_result_t result =
        mano_gl_program_cache_load(backend->cache, &backend->api);

    if (result.status != MANO_OK || result.program == 0U) {
        return result.status == MANO_OK ? MANO_ERR_STATE : result.status;
    }

    backend->shader_program = result.program;

    mano_log_message(MANO_LOG_LEVEL_INFO,
                     mano_i18n_embedded_key_logShaderCacheLoaded);

    return MANO_OK;
}

static void use_frame(mano_gl_backend_t *backend, mano_pixel_size_t surface) {
    mano_gl_api_t *api = &backend->api;

    if (mano_gl_capture_surface_frame_bound(backend->capture)) {
        const mano_pixel_size_t captured =
            mano_gl_capture_surface_size(backend->capture);

        api->bind_framebuffer(
            MANO_GL_FRAMEBUFFER,
            mano_gl_capture_surface_framebuffer(backend->capture));

        backend->pixel_height = captured.height;
        api->viewport(0, 0, captured.width, captured.height);
        mano_gl_capture_surface_mark_drawn(backend->capture, true);
    } else {
        api->bind_framebuffer(MANO_GL_FRAMEBUFFER, 0U);
        backend->pixel_height = surface.height;
        api->viewport(0, 0, surface.width, surface.height);
    }

    api->enable(MANO_GL_BLEND);
    api->blend_func(MANO_GL_ONE, MANO_GL_ONE_MINUS_SRC_ALPHA);
}

static void clear_surface(mano_gl_backend_t *backend) {
    mano_gl_api_t *api = &backend->api;

    api->clear_color(CLEAR_COLOR[0], CLEAR_COLOR[1], CLEAR_COLOR[2],
                     CLEAR_COLOR[3]);

    api->clear(MANO_GL_COLOR_BUFFER_BIT);
}

// ---------------------------------------------------------------------------
// Backend ops table
// ---------------------------------------------------------------------------

static void *backend_create(void) {
    mano_gl_backend_t *backend = calloc(1U, sizeof(mano_gl_backend_t));

    if (backend == NULL) {
        return NULL;
    }

    backend->capture = mano_gl_capture_surface_create();

    if (backend->capture == NULL) {
        free(backend);
        return NULL;
    }

    return backend;
}

static void backend_destroy(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_gl_api_t *api = &backend->api;

    // `destroy` runs after a failed `initialize` too; the function loader may
    // have left every slot NULL, so nothing here calls through it unchecked.
    if (backend->capture != NULL) {
        if (api->bind_framebuffer != NULL && api->delete_framebuffers != NULL &&
            api->delete_textures != NULL) {
            mano_gl_capture_surface_release(backend->capture, api);
        }

        mano_gl_capture_surface_destroy(backend->capture);
    }

    if (backend->shader_program != 0U && api->delete_program != NULL) {
        api->delete_program(backend->shader_program);
    }

    if (api->bind_buffer != NULL &&
        (backend->vertex_uniforms != 0U || backend->fragment_uniforms != 0U)) {
        api->bind_buffer(MANO_GL_UNIFORM_BUFFER, 0U);
    }

    if (api->delete_buffers != NULL) {
        if (backend->vertex_uniforms != 0U) {
            api->delete_buffers(1, &backend->vertex_uniforms);
        }

        if (backend->fragment_uniforms != 0U) {
            api->delete_buffers(1, &backend->fragment_uniforms);
        }
    }

    if (api->bind_buffer != NULL &&
        (backend->vertex_buffer != 0U || backend->index_buffer != 0U)) {
        api->bind_buffer(MANO_GL_ARRAY_BUFFER, 0U);
        api->bind_buffer(MANO_GL_ELEMENT_ARRAY_BUFFER, 0U);
    }

    if (api->delete_buffers != NULL) {
        if (backend->vertex_buffer != 0U) {
            api->delete_buffers(1, &backend->vertex_buffer);
        }

        if (backend->index_buffer != 0U) {
            api->delete_buffers(1, &backend->index_buffer);
        }
    }

    if (api->bind_vertex_array != NULL && api->delete_vertex_arrays != NULL &&
        backend->vertex_array != 0U) {
        api->bind_vertex_array(0U);
        api->delete_vertex_arrays(1, &backend->vertex_array);
    }

    mano_gl_program_cache_destroy(backend->cache);
    free(backend);
}

static bool backend_initialize(void *state, SDL_Window *window, bool vsync,
                               mano_backend_capabilities_t *out) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || out == NULL) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    backend->window = window;

    const mano_text_result_t directory = mano_shader_cache_directory();

    if (directory.status == MANO_OK && directory.text != NULL) {
        backend->cache = mano_gl_program_cache_create(directory.text,
                                                      strlen(directory.text));
    }

    free(directory.text);

    if (mano_gl_function_loader_load(&backend->api) != MANO_OK) {
        return false;
    }

    // A context is already current on this thread (the app created it), so SDL
    // accepts the swap interval directly.
    (void)SDL_GL_SetSwapInterval(vsync ? 1 : 0);

    backend->api.get_integerv(MANO_GL_MAX_TEXTURE_SIZE,
                              &backend->max_texture_size);

    log_gl_info(backend);

    if (!create_geometry(backend)) {
        return false;
    }

    if (!create_uniform_blocks(backend)) {
        return false;
    }

    const bool loaded = cache_load(backend) == MANO_OK;

    if (!loaded && !compile_programs(backend)) {
        return false;
    }

    out->created = true;
    out->max_texture_size = backend->max_texture_size;
    out->shader_cache_pending = !loaded;
    return true;
}

static uintptr_t backend_texture_create(void *state,
                                        mano_texture_format_t format,
                                        const uint8_t *pixels, uint32_t width,
                                        uint32_t height) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return 0U;
    }

    mano_gl_api_t *api = &backend->api;
    uint32_t texture = 0U;

    api->gen_textures(1, &texture);

    if (texture == 0U) {
        return 0U;
    }

    api->bind_texture(MANO_GL_TEXTURE_2D, texture);
    api->pixel_store_i(MANO_GL_UNPACK_ALIGNMENT, 1);

    api->tex_parameter_i(MANO_GL_TEXTURE_2D, MANO_GL_TEXTURE_MIN_FILTER,
                         MANO_GL_LINEAR);

    api->tex_parameter_i(MANO_GL_TEXTURE_2D, MANO_GL_TEXTURE_MAG_FILTER,
                         MANO_GL_LINEAR);

    api->tex_parameter_i(MANO_GL_TEXTURE_2D, MANO_GL_TEXTURE_WRAP_S,
                         MANO_GL_CLAMP_TO_EDGE);

    api->tex_parameter_i(MANO_GL_TEXTURE_2D, MANO_GL_TEXTURE_WRAP_T,
                         MANO_GL_CLAMP_TO_EDGE);

    api->tex_image_2d(MANO_GL_TEXTURE_2D, 0, (int)internal_format(format),
                      (int)width, (int)height, 0, pixel_format(format),
                      MANO_GL_UNSIGNED_BYTE, pixels);

    const uint32_t error = api->get_error();

    if (error != MANO_GL_NO_ERROR) {
        log_upload_failed(width, height, error);
        api->delete_textures(1, &texture);
        return 0U;
    }

    api->bind_texture(MANO_GL_TEXTURE_2D, 0U);
    return (uintptr_t)texture;
}

static void backend_texture_destroy(void *state, uintptr_t handle) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;
    const uint32_t texture = (uint32_t)handle;

    if (backend == NULL || texture == 0U) {
        return;
    }

    backend->api.delete_textures(1, &texture);
}

static mano_status_t backend_texture_update(void *state, uintptr_t handle,
                                            mano_texture_format_t format,
                                            mano_texture_rect_t region,
                                            const uint8_t *pixels) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || handle == 0U || pixels == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_gl_api_t *api = &backend->api;
    const uint32_t texture = (uint32_t)handle;

    api->bind_texture(MANO_GL_TEXTURE_2D, texture);
    api->pixel_store_i(MANO_GL_UNPACK_ALIGNMENT, 1);
    api->pixel_store_i(MANO_GL_UNPACK_ROW_LENGTH, 0);

    api->tex_sub_image_2d(MANO_GL_TEXTURE_2D, 0, region.x, region.y,
                          (int)region.width, (int)region.height,
                          pixel_format(format), MANO_GL_UNSIGNED_BYTE, pixels);

    const uint32_t error = api->get_error();

    api->bind_texture(MANO_GL_TEXTURE_2D, 0U);

    if (error != MANO_GL_NO_ERROR) {
        log_update_failed((int)region.width, (int)region.height, error);
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

static void backend_begin_frame(void *state, mano_pixel_size_t surface) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    use_frame(backend, surface);
    clear_surface(backend);
}

static void backend_use_frame(void *state, mano_pixel_size_t surface) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    use_frame(backend, surface);
}

static bool backend_capture_begin(void *state, mano_pixel_size_t surface) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_STATE;
    }

    const mano_gl_capture_request_t request = {
        .max_texture_size = backend->max_texture_size,
        .width = surface.width,
        .height = surface.height,
    };

    return mano_gl_capture_surface_begin(backend->capture, &backend->api,
                                         request);
}

static mano_status_t backend_capture_frame_begin(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || !mano_gl_capture_surface_active(backend->capture) ||
        mano_gl_capture_surface_framebuffer(backend->capture) == 0U) {
        return MANO_ERR_STATE;
    }

    (void)mano_gl_capture_surface_frame_begin(backend->capture);

    use_frame(backend, mano_gl_capture_surface_size(backend->capture));
    clear_surface(backend);
    return MANO_OK;
}

static void backend_capture_frame_end(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_gl_capture_surface_frame_end(backend->capture);
}

static mano_bytes_result_t backend_capture_read(void *state,
                                                mano_pixel_size_t *surface) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        const mano_bytes_result_t failed = {MANO_ERR_STATE, NULL, 0U};
        return failed;
    }

    return mano_gl_capture_surface_read(backend->capture, &backend->api,
                                        surface);
}

static void backend_capture_end(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || !mano_gl_capture_surface_active(backend->capture)) {
        return;
    }

    mano_gl_capture_surface_release(backend->capture, &backend->api);
}

static mano_status_t backend_upload_stream(void *state, const void *vertices,
                                           size_t vertex_bytes,
                                           const void *indices,
                                           size_t index_bytes) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_STATE;
    }

    mano_gl_api_t *api = &backend->api;

    api->bind_buffer(MANO_GL_ARRAY_BUFFER, backend->vertex_buffer);

    api->buffer_data(MANO_GL_ARRAY_BUFFER, (ptrdiff_t)vertex_bytes, vertices,
                     MANO_GL_STREAM_DRAW);

    api->bind_buffer(MANO_GL_ELEMENT_ARRAY_BUFFER, backend->index_buffer);

    api->buffer_data(MANO_GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)index_bytes,
                     indices, MANO_GL_STREAM_DRAW);

    return MANO_OK;
}

static void backend_use_pipeline(void *state, mano_pipeline_t kind,
                                 mano_pixel_size_t surface) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;
    (void)kind;

    if (backend == NULL) {
        return;
    }

    mano_gl_api_t *api = &backend->api;

    if (!backend->active_pipeline_set ||
        backend->active_pipeline != MANO_PIPELINE_UI) {
        api->use_program(backend->shader_program);
        backend->active_pipeline = MANO_PIPELINE_UI;
        backend->active_pipeline_set = true;
    }

    const float screen[4] = {(float)surface.width, (float)surface.height, 0.0F,
                             0.0F};

    api->bind_buffer(MANO_GL_UNIFORM_BUFFER, backend->vertex_uniforms);

    api->buffer_data(MANO_GL_UNIFORM_BUFFER, (ptrdiff_t)sizeof(screen), screen,
                     MANO_GL_STREAM_DRAW);
}

static void backend_set_clip(void *state, const float *rect,
                             size_t rect_count) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    float clip[4] = {0.0F, 0.0F, 0.0F, 0.0F};

    if (rect != NULL) {
        const size_t copy_count = rect_count < 4U ? rect_count : 4U;

        for (size_t index = 0U; index < copy_count; ++index) {
            clip[index] = rect[index];
        }
    }

    clip[1] = (float)backend->pixel_height - clip[1] - clip[3];

    for (size_t index = 0U; index < 4U; ++index) {
        backend->fragment_values[index] = clip[index];
    }

    upload_fragment_uniforms(backend);
}

static void backend_set_text_mode(void *state, bool sdf) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || backend->text_mode == sdf) {
        return;
    }

    backend->text_mode = sdf;
    backend->fragment_values[4] = sdf ? 1.0F : 0.0F;
    upload_fragment_uniforms(backend);
}

static void backend_set_crossfade(void *state, const float *params,
                                  size_t param_count) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    const bool on =
        params != NULL && param_count == (size_t)MANO_CROSSFADE_PARAM_COUNT;

    bool same = on == backend->crossfade;

    if (same && on) {
        same = memcmp(params, &backend->fragment_values[8],
                      (size_t)MANO_CROSSFADE_PARAM_COUNT * sizeof(float)) == 0;
    }

    if (same) {
        return;
    }

    // The block's tail is the blend exactly as its caller composed it, flag
    // and weight included, so turning the path off is one cleared run.
    backend->crossfade = on;

    if (on) {
        for (size_t index = 0U; index < (size_t)MANO_CROSSFADE_PARAM_COUNT;
             ++index) {
            backend->fragment_values[8U + index] = params[index];
        }
    } else {
        for (size_t index = 8U; index < (size_t)MANO_GL_FRAGMENT_VALUE_COUNT;
             ++index) {
            backend->fragment_values[index] = 0.0F;
        }
    }

    upload_fragment_uniforms(backend);
}

static void backend_clear_crossfade(void *state, uintptr_t fallback_handle) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_gl_api_t *api = &backend->api;

    api->active_texture(MANO_GL_TEXTURE0 + MANO_CROSSFADE_SLOT);
    api->bind_texture(MANO_GL_TEXTURE_2D, (uint32_t)fallback_handle);

    backend_set_crossfade(state, NULL, 0U);
}

static void backend_bind_texture(void *state, mano_texture_binding_t binding) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    backend->api.active_texture(MANO_GL_TEXTURE0 + binding.slot);
    backend->api.bind_texture(MANO_GL_TEXTURE_2D, (uint32_t)binding.handle);
}

static void backend_draw(void *state, size_t first_index, uint32_t count) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    backend->api.draw_elements(
        MANO_GL_TRIANGLES, (int)count, MANO_GL_UNSIGNED_INT,
        buffer_offset((uintptr_t)first_index * sizeof(uint32_t)));
}

static uint32_t backend_warmup_steps(const void *state) {
    (void)state;
    return 1U;
}

static void backend_warmup_step(void *state, uint32_t step) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || step > 0U) {
        return;
    }

    const float clip[4] = {0.0F, 0.0F, 800.0F, 600.0F};
    const mano_pixel_size_t surface = {.width = 800, .height = 600};

    (void)backend_upload_stream(state, WARMUP_VERTICES, sizeof(WARMUP_VERTICES),
                                WARMUP_INDICES, sizeof(WARMUP_INDICES));

    backend_use_pipeline(state, MANO_PIPELINE_UI, surface);
    backend_set_clip(state, clip, 4U);

    const mano_texture_binding_t binding = {.slot = 0U, .handle = 0U};
    backend_bind_texture(state, binding);
    backend_draw(state, 0U, 6U);
}

static mano_status_t backend_cache_load(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;
    return backend == NULL ? MANO_ERR_INVALID : cache_load(backend);
}

static void backend_cache_store(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || backend->cache == NULL ||
        backend->shader_program == 0U) {
        return;
    }

    mano_gl_program_cache_store(backend->cache, &backend->api,
                                backend->shader_program);
}

static void backend_present(void *state) {
    mano_gl_backend_t *backend = (mano_gl_backend_t *)state;

    if (backend == NULL || backend->window == NULL) {
        return;
    }

    (void)SDL_GL_SwapWindow(backend->window);
}

const mano_backend_ops_t mano_gl_ops = {
    backend_create,
    backend_destroy,
    backend_initialize,
    backend_texture_create,
    backend_texture_destroy,
    backend_texture_update,
    backend_begin_frame,
    backend_use_frame,
    backend_capture_begin,
    backend_capture_frame_begin,
    backend_capture_frame_end,
    backend_capture_read,
    backend_capture_end,
    backend_upload_stream,
    backend_use_pipeline,
    backend_set_clip,
    backend_set_text_mode,
    backend_set_crossfade,
    backend_clear_crossfade,
    backend_bind_texture,
    backend_draw,
    backend_warmup_steps,
    backend_warmup_step,
    backend_cache_load,
    backend_cache_store,
    backend_present,
};

#else

// OpenGL is only compiled on the platforms that draw with it; the declaration
// keeps this translation unit non-empty on Windows.
extern int mano_gl_backend_stub;

#endif
