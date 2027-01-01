#include "manotete/engine/gpu/gl_capture.h"

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_api_types.h"
#include "manotete/engine/gpu/gl_capture_resources.h"
#include "manotete/engine/gpu/renderer_types.h"

#include "locales_embedded.h"

#define MANO_GL_CAPTURE_MAX_DIMENSION 8192

struct mano_gl_capture_surface {
    uint32_t framebuffer;
    uint32_t texture;
    int width;
    int height;
    bool active;
    bool frame_bound;
    bool drawn;
};

// `logTextureExceedsMax` ends in a `%d`, so the ceiling is passed as an int
// while the two sizes are the unsigned pairs the template's `%u` reads.
static void log_exceeds_max(int width, int height, int limit) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logTextureExceedsMax,
                          (unsigned int)width, (unsigned int)height, limit);
}

static void log_read_failed(int width, int height, uint32_t error) {
    mano_log_message_args(
        MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logGlTextureUpdateFailed,
        (unsigned int)width, (unsigned int)height, (unsigned int)error);
}

// glReadPixels returns rows bottom-up, but video export expects the top-left
// origin the interface is laid out in; swapping the row pairs in place needs
// no temporary row because each pair is disjoint.
static void flip_rows(uint8_t *data, int height, size_t row_bytes) {
    for (int row = 0; row < height / 2; ++row) {
        uint8_t *top = data + (size_t)row * row_bytes;
        uint8_t *bottom = data + (size_t)(height - 1 - row) * row_bytes;

        for (size_t index = 0U; index < row_bytes; ++index) {
            const uint8_t swap = top[index];
            top[index] = bottom[index];
            bottom[index] = swap;
        }
    }
}

mano_gl_capture_surface_t *mano_gl_capture_surface_create(void) {
    return calloc(1U, sizeof(mano_gl_capture_surface_t));
}

void mano_gl_capture_surface_destroy(mano_gl_capture_surface_t *surface) {
    if (surface == NULL) {
        return;
    }

    free(surface);
}

mano_status_t mano_gl_capture_surface_begin(mano_gl_capture_surface_t *surface,
                                            const mano_gl_api_t *api,
                                            mano_gl_capture_request_t request) {
    if (surface == NULL || api == NULL) {
        return MANO_ERR_INVALID;
    }

    if (request.width <= 0 || request.height <= 0) {
        return MANO_ERR_INVALID;
    }

    int limit = MANO_GL_CAPTURE_MAX_DIMENSION;

    if (request.max_texture_size > 0 && request.max_texture_size < limit) {
        limit = request.max_texture_size;
    }

    if (request.width > limit || request.height > limit) {
        log_exceeds_max(request.width, request.height, limit);
        return MANO_ERR_RANGE;
    }

    mano_gl_capture_surface_release(surface, api);

    const mano_status_t texture_created =
        mano_gl_capture_resources_create_texture(
            api, request.width, request.height, &surface->texture);

    uint32_t framebuffer = 0U;

    const mano_status_t target_created =
        texture_created == MANO_OK ? mano_gl_capture_resources_create_target(
                                         api, surface->texture, request.width,
                                         request.height, &framebuffer)
                                   : MANO_ERR_STATE;

    if (target_created != MANO_OK) {
        mano_gl_capture_surface_release(surface, api);
        return MANO_ERR_STATE;
    }

    surface->framebuffer = framebuffer;
    surface->width = request.width;
    surface->height = request.height;
    surface->active = true;
    surface->frame_bound = false;
    surface->drawn = false;
    return MANO_OK;
}

void mano_gl_capture_surface_release(mano_gl_capture_surface_t *surface,
                                     const mano_gl_api_t *api) {
    if (surface == NULL || api == NULL) {
        return;
    }

    if (surface->framebuffer != 0U) {
        api->bind_framebuffer(MANO_GL_FRAMEBUFFER, 0U);
        api->delete_framebuffers(1, &surface->framebuffer);
        surface->framebuffer = 0U;
    }

    if (surface->texture != 0U) {
        api->delete_textures(1, &surface->texture);
        surface->texture = 0U;
    }

    surface->width = 0;
    surface->height = 0;
    surface->active = false;
    surface->frame_bound = false;
    surface->drawn = false;
}

mano_bytes_result_t
mano_gl_capture_surface_read(mano_gl_capture_surface_t *surface,
                             const mano_gl_api_t *api,
                             mano_pixel_size_t *reported) {
    mano_bytes_result_t result = {MANO_ERR_INVALID, NULL, 0U};

    if (surface == NULL || api == NULL || reported == NULL) {
        return result;
    }

    if (!surface->active || !surface->drawn || surface->framebuffer == 0U ||
        surface->texture == 0U) {
        result.status = MANO_ERR_STATE;
        return result;
    }

    const size_t row_bytes = (size_t)surface->width * 4U;
    const size_t row_count = (size_t)surface->height;
    const size_t frame_bytes = row_bytes * row_count;

    if (surface->height > 0 && frame_bytes / row_count != row_bytes) {
        result.status = MANO_ERR_RANGE;
        return result;
    }

    uint8_t *data = malloc(frame_bytes == 0U ? 1U : frame_bytes);

    if (data == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    api->bind_framebuffer(MANO_GL_FRAMEBUFFER, surface->framebuffer);
    api->pixel_store_i(MANO_GL_PACK_ALIGNMENT, 1);

    api->read_pixels(0, 0, surface->width, surface->height, MANO_GL_RGBA,
                     MANO_GL_UNSIGNED_BYTE, data);

    const uint32_t error = api->get_error();

    api->pixel_store_i(MANO_GL_PACK_ALIGNMENT, 4);
    api->bind_framebuffer(MANO_GL_FRAMEBUFFER, 0U);

    if (error != MANO_GL_NO_ERROR) {
        log_read_failed(surface->width, surface->height, error);
        free(data);
        result.status = MANO_ERR_STATE;
        return result;
    }

    flip_rows(data, surface->height, row_bytes);

    reported->width = surface->width;
    reported->height = surface->height;

    result.status = MANO_OK;
    result.data = data;
    result.size = frame_bytes;
    return result;
}

bool mano_gl_capture_surface_active(const mano_gl_capture_surface_t *surface) {
    return surface != NULL && surface->active;
}

bool mano_gl_capture_surface_frame_bound(
    const mano_gl_capture_surface_t *surface) {
    return surface != NULL && surface->frame_bound;
}

uint32_t
mano_gl_capture_surface_framebuffer(const mano_gl_capture_surface_t *surface) {
    if (surface == NULL || !surface->active) {
        return 0U;
    }

    return surface->framebuffer;
}

mano_pixel_size_t
mano_gl_capture_surface_size(const mano_gl_capture_surface_t *surface) {
    const mano_pixel_size_t zero = {.width = 0, .height = 0};

    if (surface == NULL || !surface->active) {
        return zero;
    }

    const mano_pixel_size_t size = {.width = surface->width,
                                    .height = surface->height};

    return size;
}

mano_status_t
mano_gl_capture_surface_frame_begin(mano_gl_capture_surface_t *surface) {
    if (surface == NULL || !surface->active) {
        return MANO_ERR_STATE;
    }

    surface->frame_bound = true;
    return MANO_OK;
}

void mano_gl_capture_surface_frame_end(mano_gl_capture_surface_t *surface) {
    if (surface != NULL) {
        surface->frame_bound = false;
    }
}

void mano_gl_capture_surface_mark_drawn(mano_gl_capture_surface_t *surface,
                                        bool drawn) {
    if (surface != NULL) {
        surface->drawn = drawn;
    }
}

#else

extern int mano_gl_capture_stub;

#endif
