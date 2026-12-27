#include "manotete/engine/gpu/d3d11_capture_resources.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/d3d11_capture.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu {
namespace {
D3D11_TEXTURE2D_DESC
capture_texture_description(const capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = static_cast<UINT>(surface.width);
    texture.Height = static_cast<UINT>(surface.height);
    texture.MipLevels = 1;
    texture.ArraySize = 1;
    texture.SampleDesc.Count = 1;
    return texture;
}
} // namespace

bool d3d11_capture_resources::create_color(ID3D11Device *device,
                                           capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture = capture_texture_description(surface);

    texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_RENDER_TARGET;

    if (FAILED(device->CreateTexture2D(&texture, nullptr, &surface.color))) {
        core::log_error(i18n::key::logD3dTextureFailed,
                        static_cast<unsigned>(surface.width),
                        static_cast<unsigned>(surface.height));

        return false;
    }

    const HRESULT result =
        device->CreateRenderTargetView(surface.color, nullptr, &surface.target);

    if (FAILED(result)) {
        core::log_error(i18n::key::logRenderTargetViewFailed,
                        static_cast<unsigned>(result));

        return false;
    }

    return true;
}

bool d3d11_capture_resources::create_depth_stencil(ID3D11Device *device,
                                                   capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture = capture_texture_description(surface);

    texture.Format = DXGI_FORMAT_R24G8_TYPELESS;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(device->CreateTexture2D(&texture, nullptr,
                                       &surface.depth_stencil_texture))) {
        core::log_error(i18n::key::logStencilTextureFailed);
        return false;
    }

    // The window frame clears stencil, so the capture target carries the
    // same depth-stencil attachment as the window path.
    D3D11_DEPTH_STENCIL_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;

    if (FAILED(device->CreateDepthStencilView(surface.depth_stencil_texture,
                                              &view,
                                              &surface.depth_stencil_view))) {
        core::log_error(i18n::key::logDepthStencilViewFailed);
        return false;
    }

    return true;
}

bool d3d11_capture_resources::create_staging(ID3D11Device *device,
                                             capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture = capture_texture_description(surface);

    texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture.Usage = D3D11_USAGE_STAGING;
    texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    if (FAILED(device->CreateTexture2D(&texture, nullptr, &surface.staging))) {
        core::log_error(i18n::key::logD3dTextureFailed,
                        static_cast<unsigned>(surface.width),
                        static_cast<unsigned>(surface.height));

        return false;
    }

    return true;
}
} // namespace manotete::engine::gpu
