#include "manotete/engine/gpu/d3d11_capture.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/d3d11_capture_resources.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu::d3d11_detail {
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

    if (!detail::d3d11_capture_resources::create_color(device, surface) ||
        !detail::d3d11_capture_resources::create_depth_stencil(device,
                                                               surface) ||
        !detail::d3d11_capture_resources::create_staging(device, surface)) {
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
