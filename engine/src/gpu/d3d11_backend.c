#include "manotete/engine/gpu/d3d11_backend.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/backend_types.h"
#include "manotete/engine/gpu/d3d11_output.h"
#include "manotete/engine/gpu/d3d11_states.h"
#include "manotete/engine/gpu/renderer_types.h"

#define D3D11_BACKEND_MAX_TEXTURE_SIZE 16384

// The opaque state the table's `create` hands back: the output (device, swap
// chain, framebuffers, capture target) and the states (shaders, fixed-function
// objects, dynamic buffers) that draw onto it.
typedef struct {
    mano_d3d11_output_t *output;
    mano_d3d11_states_t *states;
} mano_d3d11_backend_t;

static void backend_destroy(void *state);

static void *backend_create(void) {
    mano_d3d11_backend_t *backend = calloc(1U, sizeof(mano_d3d11_backend_t));

    if (backend == NULL) {
        return NULL;
    }

    backend->output = mano_d3d11_output_create();
    backend->states = mano_d3d11_states_create();

    if (backend->output == NULL || backend->states == NULL) {
        backend_destroy(backend);
        return NULL;
    }

    return backend;
}

static void backend_destroy(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_output_unbind_frame(backend->output);
    mano_d3d11_states_shutdown(backend->states);
    mano_d3d11_output_destroy(backend->output);
    mano_d3d11_states_destroy(backend->states);
    free(backend);
}

static bool backend_initialize(void *state, SDL_Window *window, bool vsync,
                               mano_backend_capabilities_t *out) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL || out == NULL) {
        return false;
    }

    memset(out, 0, sizeof(*out));

    if (mano_d3d11_output_initialize(backend->output, window, vsync) !=
        MANO_OK) {
        return MANO_ERR_STATE;
    }

    if (mano_d3d11_states_initialize(
            backend->states, mano_d3d11_output_device(backend->output),
            mano_d3d11_output_context(backend->output)) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    out->created = true;
    out->max_texture_size = D3D11_BACKEND_MAX_TEXTURE_SIZE;
    out->shader_cache_pending =
        mano_d3d11_output_cache_load(backend->output) != MANO_OK;
    return true;
}

static uintptr_t backend_texture_create(void *state,
                                        mano_texture_format_t format,
                                        const uint8_t *pixels, uint32_t width,
                                        uint32_t height) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return 0U;
    }

    const mano_pixel_size_t surface = {.width = (int)width,
                                       .height = (int)height};

    return mano_d3d11_states_texture_create(backend->states, format, pixels,
                                            surface);
}

static void backend_texture_destroy(void *state, uintptr_t handle) {
    (void)state;
    mano_d3d11_states_texture_destroy(handle);
}

static mano_status_t backend_texture_update(void *state, uintptr_t handle,
                                            mano_texture_format_t format,
                                            mano_texture_rect_t region,
                                            const uint8_t *pixels) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_STATE;
    }

    return mano_d3d11_states_texture_update(backend->states, handle, format,
                                            region, pixels);
}

// Binds the current frame without clearing it: the output decides whether the
// frame renders into the window or the capture target.
static void backend_use_frame(void *state, mano_pixel_size_t surface) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    if (mano_d3d11_output_prepare_frame(backend->output, surface) != MANO_OK) {
        return;
    }
    const mano_pixel_size_t target =
        mano_d3d11_output_target_size(backend->output);

    mano_d3d11_states_apply_frame(
        backend->states, mano_d3d11_output_render_target(backend->output),
        mano_d3d11_output_depth_stencil_view(backend->output), target);
}

static void backend_begin_frame(void *state, mano_pixel_size_t surface) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    backend_use_frame(state, surface);
    mano_d3d11_output_clear_frame(backend->output, surface);
}

static mano_status_t backend_capture_begin(void *state,
                                           mano_pixel_size_t surface) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_STATE;
    }

    return mano_d3d11_output_capture_begin(backend->output, surface);
}

static mano_status_t backend_capture_frame_begin(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_STATE;
    }

    if (mano_d3d11_output_capture_frame_begin(backend->output) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    const mano_pixel_size_t target =
        mano_d3d11_output_target_size(backend->output);

    backend_use_frame(state, target);
    mano_d3d11_output_clear_frame(backend->output, target);
    return MANO_OK;
}

static void backend_capture_frame_end(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_output_capture_frame_end(backend->output);
}

static mano_bytes_result_t backend_capture_read(void *state,
                                                mano_pixel_size_t *surface) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        const mano_bytes_result_t failed = {MANO_ERR_STATE, NULL, 0U};
        return failed;
    }

    return mano_d3d11_output_capture_read(backend->output, surface);
}

static void backend_capture_end(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_output_capture_end(backend->output);
}

static mano_status_t backend_upload_stream(void *state, const void *vertices,
                                           size_t vertex_bytes,
                                           const void *indices,
                                           size_t index_bytes) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_STATE;
    }

    return mano_d3d11_states_upload_stream(backend->states, vertices,
                                           vertex_bytes, indices, index_bytes);
}

static void backend_use_pipeline(void *state, mano_pipeline_t kind,
                                 mano_pixel_size_t surface) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_use_pipeline(backend->states, kind, surface);
}

static void backend_set_clip(void *state, const float *rect,
                             size_t rect_count) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_set_clip(backend->states, rect, rect_count);
}

static void backend_set_text_mode(void *state, bool sdf) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_set_text_mode(backend->states, sdf);
}

static void backend_set_crossfade(void *state, const float *params,
                                  size_t param_count) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_set_crossfade(backend->states, params, param_count);
}

// The C++ backend base class provided this as its default implementation:
// leave the blend off and point its slot at the transparent fallback, because
// the ui shader samples both slots whether or not a batch cross-fades.
static void backend_clear_crossfade(void *state, uintptr_t fallback_handle) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    const mano_texture_binding_t binding = {.slot = MANO_CROSSFADE_SLOT,
                                            .handle = fallback_handle};

    mano_d3d11_states_bind_texture(backend->states, binding);
    mano_d3d11_states_set_crossfade(backend->states, NULL, 0U);
}

static void backend_bind_texture(void *state, mano_texture_binding_t binding) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_bind_texture(backend->states, binding);
}

static void backend_draw(void *state, size_t first_index, uint32_t count) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_draw(backend->states, first_index, count);
}

static uint32_t backend_warmup_steps(const void *state) {
    (void)state;
    return mano_d3d11_states_warmup_steps();
}

static void backend_warmup_step(void *state, uint32_t step) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_states_warmup_step(backend->states, step);
}

static mano_status_t backend_cache_load(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_d3d11_output_cache_load(backend->output);
}

static void backend_cache_store(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_output_cache_store(backend->output);
}

static void backend_present(void *state) {
    mano_d3d11_backend_t *backend = (mano_d3d11_backend_t *)state;

    if (backend == NULL) {
        return;
    }

    mano_d3d11_output_present(backend->output);
}

const mano_backend_ops_t mano_d3d11_ops = {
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

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_backend_stub;

#endif
