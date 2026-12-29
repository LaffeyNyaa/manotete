#include "manotete/engine/gpu/d3d11_capture.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <windows.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/d3d11_capture_resources.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/gpu/renderer_types.h"

#include "locales_embedded.h"

struct mano_d3d11_capture_surface {
    ID3D11Texture2D *color;
    ID3D11RenderTargetView *target;
    ID3D11Texture2D *depth_stencil_texture;
    ID3D11DepthStencilView *depth_stencil_view;
    ID3D11Texture2D *staging;
    int width;
    int height;
    bool active;
    bool frame_bound;
    bool drawn;
};

static void log_update_failed(int width, int height) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logD3dTextureUpdateFailed,
                          (unsigned int)width, (unsigned int)height);
}

mano_d3d11_capture_surface_t *mano_d3d11_capture_surface_create(void) {
    return calloc(1U, sizeof(mano_d3d11_capture_surface_t));
}

void mano_d3d11_capture_surface_destroy(mano_d3d11_capture_surface_t *surface) {
    if (surface == NULL) {
        return;
    }

    mano_d3d11_capture_surface_release(surface);
    free(surface);
}

void mano_d3d11_capture_surface_release(mano_d3d11_capture_surface_t *surface) {
    if (surface == NULL) {
        return;
    }

    MANO_D3D11_RELEASE(surface->target);
    MANO_D3D11_RELEASE(surface->depth_stencil_view);
    MANO_D3D11_RELEASE(surface->depth_stencil_texture);
    MANO_D3D11_RELEASE(surface->staging);
    MANO_D3D11_RELEASE(surface->color);

    surface->width = 0;
    surface->height = 0;
    surface->active = false;
    surface->frame_bound = false;
    surface->drawn = false;
}

bool mano_d3d11_capture_surface_begin(mano_d3d11_capture_surface_t *surface,
                                      ID3D11Device *device,
                                      ID3D11DeviceContext *context,
                                      mano_pixel_size_t size) {
    if (surface == NULL || device == NULL) {
        return false;
    }

    // An active surface is still bound to the output's render target list, so
    // the binding has to drop before its views are released.
    if (surface->active && context != NULL) {
        context->lpVtbl->OMSetRenderTargets(context, 0U, NULL, NULL);
    }

    mano_d3d11_capture_surface_release(surface);
    surface->width = size.width;
    surface->height = size.height;

    if (!mano_d3d11_capture_resources_create_color(
            device, size, &surface->color, &surface->target) ||
        !mano_d3d11_capture_resources_create_depth_stencil(
            device, size, &surface->depth_stencil_texture,
            &surface->depth_stencil_view) ||
        !mano_d3d11_capture_resources_create_staging(device, size,
                                                     &surface->staging)) {
        mano_d3d11_capture_surface_release(surface);
        return false;
    }

    surface->active = true;
    return true;
}

void mano_d3d11_capture_surface_end(mano_d3d11_capture_surface_t *surface,
                                    ID3D11DeviceContext *context) {
    if (surface == NULL || !surface->active) {
        return;
    }

    if (context != NULL) {
        context->lpVtbl->OMSetRenderTargets(context, 0U, NULL, NULL);
    }

    mano_d3d11_capture_surface_release(surface);
}

mano_bytes_result_t
mano_d3d11_capture_surface_read(mano_d3d11_capture_surface_t *surface,
                                ID3D11DeviceContext *context,
                                mano_pixel_size_t *size) {
    mano_bytes_result_t result = {MANO_ERR_INVALID, NULL, 0U};

    if (surface == NULL || context == NULL || size == NULL) {
        return result;
    }

    if (!surface->active || !surface->drawn || surface->color == NULL ||
        surface->staging == NULL) {
        result.status = MANO_ERR_STATE;
        return result;
    }

    const size_t row_bytes = (size_t)surface->width * 4U;
    const size_t row_count = (size_t)surface->height;
    const size_t frame_bytes = row_bytes * row_count;

    uint8_t *out = (uint8_t *)malloc(frame_bytes == 0U ? 1U : frame_bytes);

    if (out == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    context->lpVtbl->OMSetRenderTargets(context, 0U, NULL, NULL);

    context->lpVtbl->CopyResource(context, (ID3D11Resource *)surface->staging,
                                  (ID3D11Resource *)surface->color);

    D3D11_MAPPED_SUBRESOURCE mapped;
    memset(&mapped, 0, sizeof(mapped));

    if (FAILED(context->lpVtbl->Map(context, (ID3D11Resource *)surface->staging,
                                    0U, D3D11_MAP_READ, 0U, &mapped))) {
        log_update_failed(surface->width, surface->height);
        free(out);
        result.status = MANO_ERR_STATE;
        return result;
    }

    const uint8_t *source = (const uint8_t *)mapped.pData;
    const size_t pitch = (size_t)mapped.RowPitch;

    if (source != NULL) {
        if (pitch == row_bytes) {
            memcpy(out, source, frame_bytes);
        } else {
            for (size_t row = 0U; row < row_count; ++row) {
                memcpy(out + (row * row_bytes), source + (row * pitch),
                       row_bytes);
            }
        }
    }

    context->lpVtbl->Unmap(context, (ID3D11Resource *)surface->staging, 0U);

    // The caller owns the block and releases it with free.
    result.status = MANO_OK;
    result.data = out;
    result.size = frame_bytes;

    size->width = surface->width;
    size->height = surface->height;
    return result;
}

bool mano_d3d11_capture_surface_active(
    const mano_d3d11_capture_surface_t *surface) {
    return surface != NULL && surface->active;
}

bool mano_d3d11_capture_surface_frame_bound(
    const mano_d3d11_capture_surface_t *surface) {
    return surface != NULL && surface->frame_bound;
}

bool mano_d3d11_capture_surface_frame_begin(
    mano_d3d11_capture_surface_t *surface) {
    if (surface == NULL || !surface->active || surface->target == NULL) {
        return false;
    }

    surface->frame_bound = true;
    return true;
}

void mano_d3d11_capture_surface_frame_end(
    mano_d3d11_capture_surface_t *surface) {
    if (surface != NULL) {
        surface->frame_bound = false;
    }
}

void mano_d3d11_capture_surface_mark_drawn(
    mano_d3d11_capture_surface_t *surface, bool drawn) {
    if (surface != NULL) {
        surface->drawn = drawn;
    }
}

ID3D11RenderTargetView *
mano_d3d11_capture_surface_target(const mano_d3d11_capture_surface_t *surface) {
    if (surface == NULL || !surface->active) {
        return NULL;
    }

    return surface->target;
}

ID3D11DepthStencilView *mano_d3d11_capture_surface_depth_stencil_view(
    const mano_d3d11_capture_surface_t *surface) {
    if (surface == NULL || !surface->active) {
        return NULL;
    }

    return surface->depth_stencil_view;
}

mano_pixel_size_t
mano_d3d11_capture_surface_size(const mano_d3d11_capture_surface_t *surface) {
    if (surface == NULL || !surface->active) {
        const mano_pixel_size_t zero = {.width = 0, .height = 0};
        return zero;
    }

    const mano_pixel_size_t size = {.width = surface->width,
                                    .height = surface->height};

    return size;
}

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_capture_stub;

#endif
