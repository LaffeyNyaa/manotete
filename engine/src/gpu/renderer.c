#include "manotete/engine/gpu/renderer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/backend_types.h"
#include "manotete/engine/gpu/renderer_state.h"
#include "manotete/engine/gpu/renderer_state_types.h"
#include "manotete/engine/gpu/renderer_types.h"

#include "locales_embedded.h"

struct mano_renderer {
    SDL_Window *window;
    mano_renderer_state_t *state;
    const mano_backend_ops_t *ops;
    void *backend;
    mano_texture_id_t fallback;
    uintptr_t fallback_handle;
};

// The renderer only hands work to a complete table: `initialize` is where a
// backend proves its device exists, and a table with NULL at another slot
// would turn every later draw into a jump through a null pointer.
static bool ops_complete(const mano_backend_ops_t *ops) {
    if (ops == NULL || ops->create == NULL || ops->destroy == NULL ||
        ops->initialize == NULL || ops->texture_create == NULL ||
        ops->texture_destroy == NULL || ops->texture_update == NULL ||
        ops->begin_frame == NULL || ops->use_frame == NULL ||
        ops->capture_begin == NULL || ops->capture_frame_begin == NULL ||
        ops->capture_frame_end == NULL || ops->capture_read == NULL ||
        ops->capture_end == NULL || ops->upload_stream == NULL ||
        ops->use_pipeline == NULL || ops->set_clip == NULL ||
        ops->set_text_mode == NULL || ops->set_crossfade == NULL ||
        ops->clear_crossfade == NULL || ops->bind_texture == NULL ||
        ops->draw == NULL || ops->warmup_steps == NULL ||
        ops->warmup_step == NULL || ops->cache_load == NULL ||
        ops->cache_store == NULL || ops->present == NULL) {
        return false;
    }

    return true;
}

// Logs an error when the backend is missing entirely, so a platform without a
// backend never dereferences NULL.
static bool backend_ready(const mano_renderer_t *renderer) {
    if (renderer == NULL || renderer->backend == NULL ||
        renderer->ops == NULL) {
        return false;
    }

    return true;
}

static mano_texture_id_t create_texture(mano_renderer_t *renderer,
                                        mano_texture_format_t format,
                                        const uint8_t *pixels,
                                        mano_pixel_size_t surface) {
    if (!backend_ready(renderer) || pixels == NULL || surface.width <= 0 ||
        surface.height <= 0) {
        return MANO_TEXTURE_NONE;
    }

    const uint32_t width = (uint32_t)surface.width;
    const uint32_t height = (uint32_t)surface.height;
    const uint64_t texel_size = format == MANO_TEXTURE_FORMAT_R8 ? 1ULL : 4ULL;
    const uint64_t byte_count = (uint64_t)width * (uint64_t)height * texel_size;

    if (byte_count > MANO_MAX_TEXTURE_BYTES) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                              mano_i18n_embedded_key_logTextureTooLarge,
                              (unsigned int)width, (unsigned int)height);

        return MANO_TEXTURE_NONE;
    }

    const int max_texture_size =
        mano_renderer_state_max_texture_size(renderer->state);

    if (max_texture_size > 0 && (width > (uint32_t)max_texture_size ||
                                 height > (uint32_t)max_texture_size)) {
        // The template ends in %d, so the limit travels as an int.
        mano_log_message_args(
            MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logTextureExceedsMax,
            (unsigned int)width, (unsigned int)height, max_texture_size);

        return MANO_TEXTURE_NONE;
    }

    const uintptr_t handle = renderer->ops->texture_create(
        renderer->backend, format, pixels, width, height);

    if (handle == 0U) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                              mano_i18n_embedded_key_logTextureCreateNull,
                              (unsigned int)width, (unsigned int)height);

        return MANO_TEXTURE_NONE;
    }

    const mano_texture_slot_t slot = {
        .id = MANO_TEXTURE_NONE,
        .handle = handle,
        .width = surface.width,
        .height = surface.height,
        .format = format,
    };

    mano_texture_id_t id = MANO_TEXTURE_NONE;

    if (mano_renderer_state_add_texture(renderer->state, &slot, &id) !=
        MANO_OK) {
        renderer->ops->texture_destroy(renderer->backend, handle);
        return MANO_TEXTURE_NONE;
    }

    return id;
}

static void update_texture(mano_renderer_t *renderer,
                           mano_texture_format_t format, mano_texture_id_t id,
                           mano_texture_rect_t region, const uint8_t *pixels) {
    if (!backend_ready(renderer)) {
        return;
    }

    const mano_texture_slot_t *slot =
        mano_renderer_state_find_texture(renderer->state, id);

    // The backend derives the source row pitch from the format it is handed, so
    // an update in the wrong format would read past the source rows.
    const bool fits = slot != NULL && slot->format == format && region.x >= 0 &&
                      region.y >= 0 &&
                      (uint64_t)(uint32_t)region.x + (uint64_t)region.width <=
                          (uint64_t)(uint32_t)slot->width &&
                      (uint64_t)(uint32_t)region.y + (uint64_t)region.height <=
                          (uint64_t)(uint32_t)slot->height;

    if (pixels == NULL || region.width == 0U || region.height == 0U || !fits) {
        // The template takes two %u sizes followed by two %d offsets.
        mano_log_message_args(
            MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logTextureUpdateFailed,
            (unsigned int)region.width, (unsigned int)region.height,
            (int)region.x, (int)region.y);

        return;
    }

    (void)renderer->ops->texture_update(renderer->backend, slot->handle, format,
                                        region, pixels);
}

static void bind_fallback_crossfade(mano_renderer_t *renderer) {
    renderer->ops->clear_crossfade(renderer->backend,
                                   renderer->fallback_handle);
}

mano_status_t mano_renderer_create(const mano_renderer_config_t *config,
                                   mano_renderer_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (config == NULL || config->window == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_backend_ops_t *ops = mano_backend_platform_ops();

    if (!ops_complete(ops)) {
        return MANO_ERR_UNSUPPORTED;
    }

    mano_renderer_t *renderer = calloc(1U, sizeof(mano_renderer_t));

    if (renderer == NULL) {
        return MANO_ERR_ALLOC;
    }

    renderer->window = config->window;
    renderer->ops = ops;
    renderer->fallback = MANO_TEXTURE_NONE;

    renderer->state = mano_renderer_state_create();

    if (renderer->state == NULL) {
        free(renderer);
        return MANO_ERR_ALLOC;
    }

    renderer->backend = ops->create();

    if (renderer->backend == NULL) {
        mano_renderer_destroy(renderer);
        return MANO_ERR_ALLOC;
    }

    mano_backend_capabilities_t capabilities = {0};

    if (!ops->initialize(renderer->backend, config->window, config->vsync,
                         &capabilities) ||
        !capabilities.created) {
        mano_renderer_destroy(renderer);
        return MANO_ERR_STATE;
    }

    mano_renderer_state_apply_capabilities(renderer->state, &capabilities);

    const uint8_t transparent[4] = {0U, 0U, 0U, 0U};
    const mano_pixel_size_t one = {.width = 1, .height = 1};

    renderer->fallback =
        create_texture(renderer, MANO_TEXTURE_FORMAT_RGBA8, transparent, one);

    if (renderer->fallback == MANO_TEXTURE_NONE) {
        mano_renderer_destroy(renderer);
        return MANO_ERR_STATE;
    }

    const mano_texture_slot_t *entry =
        mano_renderer_state_find_texture(renderer->state, renderer->fallback);

    if (entry == NULL) {
        mano_renderer_destroy(renderer);
        return MANO_ERR_STATE;
    }

    renderer->fallback_handle = entry->handle;
    *out = renderer;
    return MANO_OK;
}

void mano_renderer_destroy(mano_renderer_t *renderer) {
    if (renderer == NULL) {
        return;
    }

    if (renderer->ops != NULL && renderer->backend != NULL) {
        if (renderer->fallback != MANO_TEXTURE_NONE) {
            const uintptr_t handle = mano_renderer_state_remove_texture(
                renderer->state, renderer->fallback);

            if (handle != 0U) {
                renderer->ops->texture_destroy(renderer->backend, handle);
            }
        }

        // Every handle still in the table belongs to the backend and has to be
        // released before the backend itself goes away.
        const size_t count = mano_renderer_state_texture_count(renderer->state);

        for (size_t index = 0U; index < count; ++index) {
            const mano_texture_slot_t *slot =
                mano_renderer_state_texture_at(renderer->state, index);

            if (slot != NULL) {
                renderer->ops->texture_destroy(renderer->backend, slot->handle);
            }
        }

        renderer->ops->destroy(renderer->backend);
    }

    mano_renderer_state_destroy(renderer->state);
    free(renderer);
}

SDL_Window *mano_renderer_window(const mano_renderer_t *renderer) {
    return renderer == NULL ? NULL : renderer->window;
}

mano_texture_id_t
mano_renderer_texture_create_rgba8(mano_renderer_t *renderer,
                                   const uint8_t *pixels,
                                   mano_pixel_size_t surface) {
    return create_texture(renderer, MANO_TEXTURE_FORMAT_RGBA8, pixels, surface);
}

mano_texture_id_t mano_renderer_texture_create_r8(mano_renderer_t *renderer,
                                                  const uint8_t *pixels,
                                                  mano_pixel_size_t surface) {
    return create_texture(renderer, MANO_TEXTURE_FORMAT_R8, pixels, surface);
}

void mano_renderer_texture_update_r8(mano_renderer_t *renderer,
                                     mano_texture_id_t id,
                                     mano_texture_rect_t region,
                                     const uint8_t *pixels) {
    update_texture(renderer, MANO_TEXTURE_FORMAT_R8, id, region, pixels);
}

void mano_renderer_texture_destroy(mano_renderer_t *renderer,
                                   mano_texture_id_t id) {
    if (!backend_ready(renderer)) {
        return;
    }

    const uintptr_t handle =
        mano_renderer_state_remove_texture(renderer->state, id);

    if (handle != 0U) {
        renderer->ops->texture_destroy(renderer->backend, handle);
    }
}

mano_pixel_size_t mano_renderer_texture_size(const mano_renderer_t *renderer,
                                             mano_texture_id_t id) {
    if (renderer == NULL) {
        const mano_pixel_size_t zero = {.width = 0, .height = 0};
        return zero;
    }

    return mano_renderer_state_texture_size(renderer->state, id);
}

void mano_renderer_begin_frame(mano_renderer_t *renderer,
                               mano_pixel_size_t surface) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->begin_frame(renderer->backend, surface);
    bind_fallback_crossfade(renderer);
}

void mano_renderer_draw_ui_prepare(mano_renderer_t *renderer,
                                   mano_pixel_size_t surface) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->use_frame(renderer->backend, surface);
    bind_fallback_crossfade(renderer);
}

mano_status_t mano_renderer_capture_begin(mano_renderer_t *renderer,
                                          mano_pixel_size_t surface) {
    if (!backend_ready(renderer)) {
        return MANO_ERR_STATE;
    }

    return renderer->ops->capture_begin(renderer->backend, surface);
}

mano_status_t mano_renderer_capture_frame_begin(mano_renderer_t *renderer) {
    if (!backend_ready(renderer)) {
        return MANO_ERR_STATE;
    }

    return renderer->ops->capture_frame_begin(renderer->backend);
}

void mano_renderer_capture_frame_end(mano_renderer_t *renderer) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->capture_frame_end(renderer->backend);
}

mano_bytes_result_t mano_renderer_capture_read(mano_renderer_t *renderer,
                                               mano_pixel_size_t *surface) {
    mano_bytes_result_t result = {MANO_ERR_INVALID, NULL, 0U};

    if (renderer == NULL || surface == NULL) {
        return result;
    }

    if (!backend_ready(renderer)) {
        result.status = MANO_ERR_STATE;
        return result;
    }

    return renderer->ops->capture_read(renderer->backend, surface);
}

void mano_renderer_capture_end(mano_renderer_t *renderer) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->capture_end(renderer->backend);
}

mano_status_t mano_renderer_draw_ui_upload(mano_renderer_t *renderer,
                                           const void *vertices,
                                           size_t vertex_bytes,
                                           const void *indices,
                                           size_t index_bytes) {
    if (!backend_ready(renderer)) {
        return MANO_ERR_STATE;
    }

    return renderer->ops->upload_stream(renderer->backend, vertices,
                                        vertex_bytes, indices, index_bytes);
}

void mano_renderer_draw_ui_pipeline(mano_renderer_t *renderer,
                                    mano_pipeline_t kind,
                                    mano_pixel_size_t surface) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->use_pipeline(renderer->backend, kind, surface);
}

void mano_renderer_draw_ui_clip(mano_renderer_t *renderer, const float *clip,
                                size_t clip_count) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->set_clip(renderer->backend, clip, clip_count);
}

void mano_renderer_draw_ui_text_mode(mano_renderer_t *renderer, bool sdf) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->set_text_mode(renderer->backend, sdf);
}

void mano_renderer_draw_ui_texture(mano_renderer_t *renderer,
                                   mano_texture_id_t id) {
    if (!backend_ready(renderer)) {
        return;
    }

    const mano_texture_slot_t *entry =
        mano_renderer_state_find_texture(renderer->state, id);

    // A batch whose texture was destroyed or never resolved must not keep the
    // previous binding, which would paint it with an unrelated image; the
    // transparent fallback makes it paint nothing.
    const uintptr_t handle =
        entry != NULL ? entry->handle : renderer->fallback_handle;

    const mano_texture_binding_t binding = {.slot = 0U, .handle = handle};

    renderer->ops->bind_texture(renderer->backend, binding);
}

void mano_renderer_draw_ui_crossfade(mano_renderer_t *renderer,
                                     mano_texture_id_t previous,
                                     const float *params, size_t param_count) {
    if (!backend_ready(renderer)) {
        return;
    }

    if (params == NULL || param_count != MANO_CROSSFADE_PARAM_COUNT) {
        bind_fallback_crossfade(renderer);
        return;
    }

    const mano_texture_slot_t *entry =
        mano_renderer_state_find_texture(renderer->state, previous);

    const uintptr_t handle =
        entry != NULL ? entry->handle : renderer->fallback_handle;

    const mano_texture_binding_t binding = {.slot = MANO_CROSSFADE_SLOT,
                                            .handle = handle};

    renderer->ops->bind_texture(renderer->backend, binding);
    renderer->ops->set_crossfade(renderer->backend, params, param_count);
}

void mano_renderer_draw_ui_triangles(mano_renderer_t *renderer,
                                     size_t first_index, uint32_t count) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->draw(renderer->backend, first_index, count);
}

void mano_renderer_present(mano_renderer_t *renderer) {
    if (!backend_ready(renderer)) {
        return;
    }

    renderer->ops->present(renderer->backend);
}

bool mano_renderer_shader_cache_pending(const mano_renderer_t *renderer) {
    if (renderer == NULL) {
        return false;
    }

    return mano_renderer_state_shader_cache_pending(renderer->state);
}

bool mano_renderer_shader_cache_advance(mano_renderer_t *renderer) {
    if (!backend_ready(renderer)) {
        return false;
    }

    if (!mano_renderer_state_shader_cache_pending(renderer->state)) {
        return false;
    }

    const uint32_t total = renderer->ops->warmup_steps(renderer->backend);

    // The warm-up draws with the ui shader, which references both samplers.
    bind_fallback_crossfade(renderer);

    if (mano_renderer_state_advance_warmup(renderer->state, total)) {
        renderer->ops->warmup_step(
            renderer->backend,
            mano_renderer_state_warmup_step(renderer->state) - 1U);

        return true;
    }

    renderer->ops->cache_store(renderer->backend);

    mano_log_message(MANO_LOG_LEVEL_INFO,
                     mano_i18n_embedded_key_logShaderCacheStored);

    return false;
}

mano_shader_cache_status_t
mano_renderer_shader_cache_progress(const mano_renderer_t *renderer) {
    if (renderer == NULL || renderer->ops == NULL) {
        const mano_shader_cache_status_t zero = {.step = 0U, .total = 0U};
        return zero;
    }

    const mano_shader_cache_status_t status = {
        .step = mano_renderer_state_warmup_step(renderer->state),
        .total = renderer->ops->warmup_steps(renderer->backend),
    };

    return status;
}
