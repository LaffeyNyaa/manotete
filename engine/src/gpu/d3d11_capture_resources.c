#include "manotete/engine/gpu/d3d11_capture_resources.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <windows.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/gpu/renderer_types.h"

#include "locales_embedded.h"

// The description every capture texture starts from: one mip, one array slice,
// one sample, sized to the surface. Each factory fills in the format, usage and
// bind flags its resource needs.
static D3D11_TEXTURE2D_DESC
capture_texture_description(mano_pixel_size_t size) {
    D3D11_TEXTURE2D_DESC texture;
    memset(&texture, 0, sizeof(texture));

    texture.Width = (UINT)size.width;
    texture.Height = (UINT)size.height;
    texture.MipLevels = 1U;
    texture.ArraySize = 1U;
    texture.SampleDesc.Count = 1U;
    return texture;
}

static void log_texture_failed(mano_pixel_size_t size) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logD3dTextureFailed,
                          (unsigned int)size.width, (unsigned int)size.height);
}

static void log_result_failed(const char *key, HRESULT result) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR, key, (unsigned int)result);
}

mano_status_t mano_d3d11_capture_resources_create_color(
    ID3D11Device *device, mano_pixel_size_t size, ID3D11Texture2D **color,
    ID3D11RenderTargetView **target) {
    if (device == NULL || color == NULL || target == NULL) {
        return MANO_ERR_INVALID;
    }

    D3D11_TEXTURE2D_DESC texture = capture_texture_description(size);
    texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_RENDER_TARGET;

    ID3D11Texture2D *created = NULL;

    if (FAILED(device->lpVtbl->CreateTexture2D(device, &texture, NULL,
                                               &created))) {
        log_texture_failed(size);
        return MANO_ERR_STATE;
    }

    ID3D11RenderTargetView *view = NULL;

    const HRESULT result = device->lpVtbl->CreateRenderTargetView(
        device, (ID3D11Resource *)created, NULL, &view);

    if (FAILED(result)) {
        log_result_failed(mano_i18n_embedded_key_logRenderTargetViewFailed,
                          result);

        MANO_D3D11_RELEASE(created);
        return MANO_ERR_STATE;
    }

    *color = created;
    *target = view;
    return MANO_OK;
}

mano_status_t mano_d3d11_capture_resources_create_depth_stencil(
    ID3D11Device *device, mano_pixel_size_t size, ID3D11Texture2D **texture,
    ID3D11DepthStencilView **view) {
    if (device == NULL || texture == NULL || view == NULL) {
        return MANO_ERR_INVALID;
    }

    D3D11_TEXTURE2D_DESC description = capture_texture_description(size);
    description.Format = DXGI_FORMAT_R24G8_TYPELESS;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    ID3D11Texture2D *created = NULL;

    if (FAILED(device->lpVtbl->CreateTexture2D(device, &description, NULL,
                                               &created))) {
        mano_log_message(MANO_LOG_LEVEL_ERROR,
                         mano_i18n_embedded_key_logStencilTextureFailed);

        return MANO_ERR_STATE;
    }

    // The window frame clears stencil, so the capture target carries the same
    // depth-stencil attachment as the window path.
    D3D11_DEPTH_STENCIL_VIEW_DESC view_description;
    memset(&view_description, 0, sizeof(view_description));
    view_description.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    view_description.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;

    ID3D11DepthStencilView *created_view = NULL;

    if (FAILED(device->lpVtbl->CreateDepthStencilView(
            device, (ID3D11Resource *)created, &view_description,
            &created_view))) {
        mano_log_message(MANO_LOG_LEVEL_ERROR,
                         mano_i18n_embedded_key_logDepthStencilViewFailed);

        MANO_D3D11_RELEASE(created);
        return MANO_ERR_STATE;
    }

    *texture = created;
    *view = created_view;
    return MANO_OK;
}

mano_status_t mano_d3d11_capture_resources_create_staging(
    ID3D11Device *device, mano_pixel_size_t size, ID3D11Texture2D **staging) {
    if (device == NULL || staging == NULL) {
        return MANO_ERR_INVALID;
    }

    D3D11_TEXTURE2D_DESC texture = capture_texture_description(size);
    texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture.Usage = D3D11_USAGE_STAGING;
    texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    ID3D11Texture2D *created = NULL;

    if (FAILED(device->lpVtbl->CreateTexture2D(device, &texture, NULL,
                                               &created))) {
        log_texture_failed(size);
        return MANO_ERR_STATE;
    }

    *staging = created;
    return MANO_OK;
}

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_capture_resources_stub;

#endif
