#include "manotete/engine/gpu/d3d11_output.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/d3d11_capture.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

#include "shaders_embedded.h"

namespace manotete::engine::gpu {
namespace {
using d3d11_detail::d3d11_helpers;
using d3d11_detail::iid_of;

/// Marks the cached shaders as belonging to this backend; a view because the
/// fingerprint hashes it without copying.
constexpr std::string_view shader_cache_format = "manoteted3d11";

constexpr std::array<float, 4> clear_color = {0.086F, 0.071F, 0.122F, 1.0F};
constexpr int max_capture_dimension = 8192;

/// Copies a wide adapter name into a UTF-8 string the logger can print.
std::string narrow_wide(const wchar_t *wide) {
    const int needed =
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);

    if (needed <= 0) {
        return {};
    }

    std::string narrow(static_cast<std::size_t>(needed), '\0');

    WideCharToMultiByte(CP_UTF8, 0, wide, -1, narrow.data(), needed, nullptr,
                        nullptr);

    return narrow;
}
} // namespace

struct d3d11_output::impl {
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    IDXGISwapChain1 *swapchain = nullptr;
    ID3D11RenderTargetView *target = nullptr;
    ID3D11Texture2D *depth_stencil_texture = nullptr;
    ID3D11DepthStencilView *depth_stencil_view = nullptr;
    d3d11_detail::capture_surface capture;

    bool vsync = false;
    int swapchain_width = 0;
    int swapchain_height = 0;

    UINT adapter_vendor = 0;
    UINT adapter_device = 0;
    UINT adapter_revision = 0;
    unsigned long long adapter_memory = 0;
    std::array<char, 128> adapter_description{};

    std::string cache_directory;

    [[nodiscard]] std::uint64_t fingerprint() const;

    [[nodiscard]] std::string meta_path() const;

    bool create_device();
    void snapshot_adapter();
    bool create_swapchain(SDL_Window *window);
    void release_targets();
    bool create_depth_stencil(const pixel_size &size);
    bool create_targets();
};

std::uint64_t d3d11_output::impl::fingerprint() const {
    std::uint64_t hash = core::fnv1a_bytes(shader_cache_format.data(),
                                           shader_cache_format.size());

    hash = core::fnv1a_bytes(
        static_cast<const std::uint8_t *>(shaders::ui_vert_cso),
        shaders::ui_vert_cso_size, {hash});

    hash = core::fnv1a_bytes(static_cast<const std::uint8_t *>(shaders::ui_cso),
                             shaders::ui_cso_size, {hash});

    hash = core::fnv1a_bytes(adapter_description.data(),
                             std::strlen(adapter_description.data()), {hash});

    hash = core::fnv1a_bytes(&adapter_vendor, sizeof(adapter_vendor), {hash});
    hash = core::fnv1a_bytes(&adapter_device, sizeof(adapter_device), {hash});

    hash =
        core::fnv1a_bytes(&adapter_revision, sizeof(adapter_revision), {hash});

    hash = core::fnv1a_bytes(&adapter_memory, sizeof(adapter_memory), {hash});

    return hash;
}

std::string d3d11_output::impl::meta_path() const {
    return platform::file::join(
        {.directory = cache_directory, .name = "d3d11.meta"});
}

void d3d11_output::impl::snapshot_adapter() {
    IDXGIDevice *dxgi_device = nullptr;
    IDXGIAdapter *adapter = nullptr;

    if (FAILED(device->QueryInterface(iid_of<IDXGIDevice>(),
                                      d3d11_helpers::com_out(&dxgi_device))) ||
        FAILED(dxgi_device->GetAdapter(&adapter))) {
        core::log_warning(i18n::key::logD3dAdapterQueryFailed);

        if (dxgi_device != nullptr) {
            dxgi_device->Release();
        }

        return;
    }

    IDXGIAdapter1 *adapter1 = nullptr;

    if (FAILED(adapter->QueryInterface(iid_of<IDXGIAdapter1>(),
                                       d3d11_helpers::com_out(&adapter1)))) {
        adapter->Release();
        dxgi_device->Release();
        return;
    }

    DXGI_ADAPTER_DESC1 description;

    if (SUCCEEDED(adapter1->GetDesc1(&description))) {
        adapter_vendor = description.VendorId;
        adapter_device = description.DeviceId;
        adapter_revision = description.Revision;

        adapter_memory =
            static_cast<unsigned long long>(description.DedicatedVideoMemory);

        const std::string name =
            narrow_wide(static_cast<LPCWSTR>(description.Description));

        const std::size_t copied =
            std::min(name.size(), adapter_description.size() - 1);

        std::copy_n(name.begin(), copied, adapter_description.begin());
        adapter_description.at(copied) = '\0';

        core::log_info(
            i18n::key::logD3dDeviceOn, adapter_description.data(),
            static_cast<unsigned>(adapter_memory / (1024ULL * 1024ULL)));
    }

    adapter1->Release();
    adapter->Release();
    dxgi_device->Release();
}

bool d3d11_output::impl::create_device() {
    static constexpr std::array<D3D_FEATURE_LEVEL, 1> requested = {
        D3D_FEATURE_LEVEL_11_1,
    };

    D3D_FEATURE_LEVEL granted = D3D_FEATURE_LEVEL_9_1;

    IDXGIFactory2 *factory = nullptr;
    IDXGIAdapter1 *best_adapter = nullptr;
    SIZE_T best_memory = 0;

    if (SUCCEEDED(CreateDXGIFactory1(iid_of<IDXGIFactory2>(),
                                     d3d11_helpers::com_out(&factory)))) {
        for (UINT index = 0;; ++index) {
            IDXGIAdapter1 *adapter = nullptr;

            if (factory->EnumAdapters1(index, &adapter) != S_OK) {
                break;
            }

            DXGI_ADAPTER_DESC1 description;

            if (SUCCEEDED(adapter->GetDesc1(&description)) &&
                (description.Flags &
                 static_cast<UINT>(DXGI_ADAPTER_FLAG_SOFTWARE)) == 0 &&
                description.DedicatedVideoMemory > best_memory) {
                best_memory = description.DedicatedVideoMemory;

                if (best_adapter != nullptr) {
                    best_adapter->Release();
                }

                best_adapter = adapter;

                const std::string name =
                    narrow_wide(static_cast<LPCWSTR>(description.Description));

                core::log_info(
                    i18n::key::logD3dPreferringAdapter, name.c_str(),
                    static_cast<unsigned>(best_memory / (1024ULL * 1024ULL)));
            } else {
                adapter->Release();
            }
        }
    } else {
        core::log_warning(i18n::key::logDxgiFactoryQueryFailed);
    }

    const D3D_DRIVER_TYPE driver_type = best_adapter != nullptr
                                            ? D3D_DRIVER_TYPE_UNKNOWN
                                            : D3D_DRIVER_TYPE_HARDWARE;

    HRESULT result = D3D11CreateDevice(best_adapter, driver_type, nullptr, 0,
                                       requested.data(), 1, D3D11_SDK_VERSION,
                                       &device, &granted, &context);

    if (best_adapter != nullptr) {
        best_adapter->Release();
    }

    if (FAILED(result)) {
        core::log_info(i18n::key::logD3dWarpFallback);

        result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                                   requested.data(), 1, D3D11_SDK_VERSION,
                                   &device, &granted, &context);
    }

    if (factory != nullptr) {
        factory->Release();
    }

    if (FAILED(result) || granted < D3D_FEATURE_LEVEL_11_1) {
        return false;
    }

    snapshot_adapter();
    return true;
}

bool d3d11_output::impl::create_swapchain(SDL_Window *window) {
    const SDL_PropertiesID properties = SDL_GetWindowProperties(window);

    HWND window_handle = static_cast<HWND>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));

    if (window_handle == nullptr) {
        core::log_error(i18n::key::logWin32HandleQueryFailed);
        return false;
    }

    IDXGIDevice *dxgi_device = nullptr;
    IDXGIAdapter *adapter = nullptr;
    IDXGIFactory2 *factory = nullptr;

    if (FAILED(device->QueryInterface(iid_of<IDXGIDevice>(),
                                      d3d11_helpers::com_out(&dxgi_device))) ||
        FAILED(dxgi_device->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(iid_of<IDXGIFactory2>(),
                                  d3d11_helpers::com_out(&factory)))) {
        core::log_error(i18n::key::logDxgiFactoryQueryFailed);

        if (factory != nullptr) {
            factory->Release();
        }

        if (adapter != nullptr) {
            adapter->Release();
        }

        if (dxgi_device != nullptr) {
            dxgi_device->Release();
        }

        return false;
    }

    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);

    DXGI_SWAP_CHAIN_DESC1 description{};
    description.Width = static_cast<UINT>(std::max(width, 1));
    description.Height = static_cast<UINT>(std::max(height, 1));
    description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = 2;
    description.Scaling = DXGI_SCALING_STRETCH;
    description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    description.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

    const HRESULT result = factory->CreateSwapChainForHwnd(
        device, window_handle, &description, nullptr, nullptr, &swapchain);

    if (SUCCEEDED(result)) {
        factory->MakeWindowAssociation(window_handle,
                                       DXGI_MWA_NO_WINDOW_CHANGES);
    } else {
        core::log_error(i18n::key::logSwapchainCreateFailed,
                        static_cast<unsigned>(result));
    }

    factory->Release();
    adapter->Release();
    dxgi_device->Release();
    return SUCCEEDED(result);
}

void d3d11_output::impl::release_targets() {
    if (context != nullptr) {
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    d3d11_helpers::release(target);
    d3d11_helpers::release(depth_stencil_view);
    d3d11_helpers::release(depth_stencil_texture);
}

bool d3d11_output::impl::create_depth_stencil(const pixel_size &size) {
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = static_cast<UINT>(size.width);
    texture.Height = static_cast<UINT>(size.height);
    texture.MipLevels = 1;
    texture.ArraySize = 1;
    texture.Format = DXGI_FORMAT_R24G8_TYPELESS;
    texture.SampleDesc.Count = 1;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(device->CreateTexture2D(&texture, nullptr,
                                       &depth_stencil_texture))) {
        core::log_error(i18n::key::logStencilTextureFailed);
        return false;
    }

    D3D11_DEPTH_STENCIL_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;

    if (FAILED(device->CreateDepthStencilView(depth_stencil_texture, &view,
                                              &depth_stencil_view))) {
        core::log_error(i18n::key::logDepthStencilViewFailed);
        return false;
    }

    return true;
}

bool d3d11_output::impl::create_targets() {
    ID3D11Texture2D *texture = nullptr;

    const HRESULT got = swapchain->GetBuffer(0, iid_of<ID3D11Texture2D>(),
                                             d3d11_helpers::com_out(&texture));

    if (FAILED(got)) {
        core::log_error(i18n::key::logSwapchainGetBufferFailed,
                        static_cast<unsigned>(got));

        release_targets();
        return false;
    }

    D3D11_TEXTURE2D_DESC back_buffer{};
    texture->GetDesc(&back_buffer);

    const HRESULT result =
        device->CreateRenderTargetView(texture, nullptr, &target);

    texture->Release();

    if (FAILED(result)) {
        core::log_error(i18n::key::logRenderTargetViewFailed,
                        static_cast<unsigned>(result));

        release_targets();
        return false;
    }

    // The stencil must be measured from the back buffer itself: a stencil
    // smaller than the render target makes the device discard every draw.
    const int width = static_cast<int>(back_buffer.Width);
    const int height = static_cast<int>(back_buffer.Height);

    if (!create_depth_stencil({.width = width, .height = height})) {
        release_targets();
        return false;
    }

    return true;
}

d3d11_output::d3d11_output() : impl_(std::make_unique<impl>()) {}

d3d11_output::~d3d11_output() {
    unbind_frame();
    release_device();
}

bool d3d11_output::create(SDL_Window *window, bool vsync) {
    impl_->vsync = vsync;
    impl_->cache_directory = shader_cache_directory();

    if (!impl_->create_device()) {
        core::log_error(i18n::key::logD3dDeviceCreateFailed);
        return false;
    }

    if (!impl_->create_swapchain(window)) {
        core::log_error(i18n::key::logSwapchainUnavailable);
        return false;
    }

    SDL_GetWindowSizeInPixels(window, &impl_->swapchain_width,
                              &impl_->swapchain_height);

    if (!impl_->create_targets()) {
        core::log_error(i18n::key::logRenderTargetViewsFailed);
        return false;
    }

    return true;
}

bool d3d11_output::prepare_frame(pixel_size surface) {
    if (impl_->capture.frame_bound) {
        impl_->capture.drawn = true;
        return impl_->capture.target != nullptr;
    }

    if (surface.width != impl_->swapchain_width ||
        surface.height != impl_->swapchain_height) {
        impl_->release_targets();

        const HRESULT resized = impl_->swapchain->ResizeBuffers(
            0, static_cast<UINT>(surface.width),
            static_cast<UINT>(surface.height), DXGI_FORMAT_UNKNOWN, 0);

        if (FAILED(resized)) {
            core::log_error(i18n::key::logSwapchainResizeFailed);
            return false;
        }

        if (!impl_->create_targets()) {
            return false;
        }

        impl_->swapchain_width = surface.width;
        impl_->swapchain_height = surface.height;
    }

    return impl_->target != nullptr;
}

void d3d11_output::clear_frame(const pixel_size &size) {
    ID3D11RenderTargetView *render_target_view = render_target();

    if (render_target_view == nullptr) {
        return;
    }

    pixel_size extent = size;

    if (impl_->capture.frame_bound) {
        extent = {
            .width = impl_->capture.width,
            .height = impl_->capture.height,
        };
    }

    const D3D11_RECT full{
        .left = 0,
        .top = 0,
        .right = static_cast<LONG>(extent.width),
        .bottom = static_cast<LONG>(extent.height),
    };

    impl_->context->RSSetScissorRects(1, &full);

    impl_->context->ClearRenderTargetView(render_target_view,
                                          clear_color.data());

    ID3D11DepthStencilView *depth_stencil = depth_stencil_view();

    if (depth_stencil != nullptr) {
        impl_->context->ClearDepthStencilView(depth_stencil,
                                              D3D11_CLEAR_STENCIL, 0.0F, 0U);
    }
}

void d3d11_output::present() {
    if (impl_->swapchain == nullptr) {
        return;
    }

    impl_->swapchain->Present(impl_->vsync ? 1 : 0, 0);
}

bool d3d11_output::capture_begin(pixel_size surface) {
    if (impl_->device == nullptr) {
        return false;
    }

    if (surface.width <= 0 || surface.height <= 0) {
        return false;
    }

    if (surface.width > max_capture_dimension ||
        surface.height > max_capture_dimension) {
        core::log_error(i18n::key::logTextureExceedsMax,
                        static_cast<unsigned>(surface.width),
                        static_cast<unsigned>(surface.height),
                        max_capture_dimension);

        return false;
    }

    return impl_->capture.begin(impl_->device, impl_->context, surface);
}

bool d3d11_output::capture_frame_begin() {
    d3d11_detail::capture_surface &capture = impl_->capture;

    if (!capture.active || capture.target == nullptr) {
        return false;
    }

    capture.frame_bound = true;
    return true;
}

void d3d11_output::capture_frame_end() { impl_->capture.frame_bound = false; }

bool d3d11_output::capture_read(std::vector<std::uint8_t> &pixels,
                                pixel_size &surface) {
    return impl_->capture.read(impl_->context, pixels, surface);
}

void d3d11_output::capture_end() { impl_->capture.end(impl_->context); }

void d3d11_output::target_size(pixel_size &size) const {
    if (impl_->capture.frame_bound) {
        size = {.width = impl_->capture.width, .height = impl_->capture.height};
        return;
    }

    size = {.width = impl_->swapchain_width, .height = impl_->swapchain_height};
}

bool d3d11_output::cache_load() {
    if (impl_->cache_directory.empty()) {
        return false;
    }

    const std::string meta_path = impl_->meta_path();

    std::string meta;

    try {
        meta = platform::file::file_io::read_text(meta_path);
    } catch (const std::runtime_error &) {
        return false;
    }

    const std::uint64_t fingerprint = impl_->fingerprint();
    const std::size_t separator = meta.find(' ');

    if (separator == std::string::npos) {
        return false;
    }

    const std::string tail = meta.substr(separator + 1);

    return std::strtoull(tail.c_str(), nullptr, 16) == fingerprint;
}

void d3d11_output::cache_store() {
    if (impl_->cache_directory.empty()) {
        return;
    }

    const std::string meta =
        std::format("{} {:016x}\n", shader_cache_format, impl_->fingerprint());

    platform::file::file_io::write_text(impl_->meta_path(),
                                        std::string_view{meta});
}

ID3D11Device *d3d11_output::device() const { return impl_->device; }

ID3D11DeviceContext *d3d11_output::context() const { return impl_->context; }

ID3D11RenderTargetView *d3d11_output::render_target() const {
    return impl_->capture.frame_bound ? impl_->capture.target : impl_->target;
}

ID3D11DepthStencilView *d3d11_output::depth_stencil_view() const {
    return impl_->capture.frame_bound ? impl_->capture.depth_stencil_view
                                      : impl_->depth_stencil_view;
}

void d3d11_output::unbind_frame() {
    if (impl_->context != nullptr) {
        impl_->context->ClearState();
    }

    impl_->capture.release();
    impl_->release_targets();
}

void d3d11_output::release_device() {
    d3d11_helpers::release(impl_->swapchain);
    d3d11_helpers::release(impl_->context);
    d3d11_helpers::release(impl_->device);
}
} // namespace manotete::engine::gpu
