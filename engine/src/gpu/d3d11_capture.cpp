#include "manotete/engine/gpu/d3d11_capture.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <span>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu::d3d11_detail {
namespace {
struct capture_helpers {
    static D3D11_TEXTURE2D_DESC
    capture_texture_description(const capture_surface &surface) {
        D3D11_TEXTURE2D_DESC texture{};
        texture.Width = static_cast<UINT>(surface.width);
        texture.Height = static_cast<UINT>(surface.height);
        texture.MipLevels = 1;
        texture.ArraySize = 1;
        texture.SampleDesc.Count = 1;
        return texture;
    }

    static bool create_capture_color(ID3D11Device *device,
                                     capture_surface &surface) {
        D3D11_TEXTURE2D_DESC texture =
            capture_helpers::capture_texture_description(surface);

        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.Usage = D3D11_USAGE_DEFAULT;
        texture.BindFlags = D3D11_BIND_RENDER_TARGET;

        if (FAILED(
                device->CreateTexture2D(&texture, nullptr, &surface.color))) {
            core::log_error(i18n::key::logD3dTextureFailed,
                            static_cast<unsigned>(surface.width),
                            static_cast<unsigned>(surface.height));

            return false;
        }

        const HRESULT result = device->CreateRenderTargetView(
            surface.color, nullptr, &surface.target);

        if (FAILED(result)) {
            core::log_error(i18n::key::logRenderTargetViewFailed,
                            static_cast<unsigned>(result));

            return false;
        }

        return true;
    }

    static bool create_capture_depth_stencil(ID3D11Device *device,
                                             capture_surface &surface) {
        D3D11_TEXTURE2D_DESC texture =
            capture_helpers::capture_texture_description(surface);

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

        if (FAILED(device->CreateDepthStencilView(
                surface.depth_stencil_texture, &view,
                &surface.depth_stencil_view))) {
            core::log_error(i18n::key::logDepthStencilViewFailed);
            return false;
        }

        return true;
    }

    static bool create_capture_staging(ID3D11Device *device,
                                       capture_surface &surface) {
        D3D11_TEXTURE2D_DESC texture =
            capture_helpers::capture_texture_description(surface);

        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.Usage = D3D11_USAGE_STAGING;
        texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

        if (FAILED(
                device->CreateTexture2D(&texture, nullptr, &surface.staging))) {
            core::log_error(i18n::key::logD3dTextureFailed,
                            static_cast<unsigned>(surface.width),
                            static_cast<unsigned>(surface.height));

            return false;
        }

        return true;
    }
};
} // namespace

void capture_surface::release() {
    auto &surface = *this;
    d3d11_helpers::release(surface.target);
    d3d11_helpers::release(surface.depth_stencil_view);
    d3d11_helpers::release(surface.depth_stencil_texture);
    d3d11_helpers::release(surface.staging);
    d3d11_helpers::release(surface.color);
    surface.width = 0;
    surface.height = 0;
    surface.active = false;
    surface.frame_bound = false;
    surface.drawn = false;
}

bool capture_surface::begin(ID3D11Device *device, ID3D11DeviceContext *context,
                            const pixel_size &size) {
    auto &surface = *this;

    if (surface.active && context != nullptr) {
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    release();
    surface.width = size.width;
    surface.height = size.height;

    if (!capture_helpers::create_capture_color(device, surface) ||
        !capture_helpers::create_capture_depth_stencil(device, surface) ||
        !capture_helpers::create_capture_staging(device, surface)) {
        release();
        return false;
    }

    surface.active = true;
    return true;
}

void capture_surface::end(ID3D11DeviceContext *context) {
    auto &surface = *this;

    if (!surface.active) {
        return;
    }

    if (context != nullptr) {
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    release();
}

bool capture_surface::read(ID3D11DeviceContext *context,
                           std::vector<std::uint8_t> &pixels,
                           pixel_size &size) {
    auto &surface = *this;

    if (!surface.active || !surface.drawn || context == nullptr ||
        surface.color == nullptr || surface.staging == nullptr) {
        return false;
    }

    const std::size_t row_bytes = static_cast<std::size_t>(surface.width) * 4U;

    pixels.resize(row_bytes * static_cast<std::size_t>(surface.height));

    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->CopyResource(surface.staging, surface.color);

    D3D11_MAPPED_SUBRESOURCE mapped{};

    if (FAILED(context->Map(surface.staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        core::log_error(i18n::key::logD3dTextureUpdateFailed,
                        static_cast<unsigned>(surface.width),
                        static_cast<unsigned>(surface.height));

        return false;
    }

    const auto row_count = static_cast<std::size_t>(surface.height);
    const std::size_t frame_bytes = row_bytes * row_count;

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(mapped.pData),
        mapped.RowPitch * row_count};

    std::span<std::uint8_t> out{pixels.data(), pixels.size()};

    if (mapped.RowPitch == row_bytes) {
        std::ranges::copy(source.first(frame_bytes), out.begin());
    } else {
        for (std::size_t row = 0; row < row_count; ++row) {
            std::ranges::copy(source.subspan(row * mapped.RowPitch, row_bytes),
                              out.subspan(row * row_bytes, row_bytes).begin());
        }
    }

    context->Unmap(surface.staging, 0);

    size.width = surface.width;
    size.height = surface.height;
    return true;
}
} // namespace manotete::engine::gpu::d3d11_detail
