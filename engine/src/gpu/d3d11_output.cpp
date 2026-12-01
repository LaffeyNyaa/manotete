#include "mano/engine/gpu/d3d11_output.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>

#include "mano/engine/core/log.h"
#include "mano/engine/gpu/shader_cache.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "shaders_embedded.h"

namespace mano::engine::gpu {

namespace {

constexpr const char *shader_cache_format = "manod3d11";
constexpr float clear_color[4] = {0.086f, 0.071f, 0.122f, 1.0f};
constexpr int max_capture_dimension = 8192;

template <typename Interface> const IID &iid_of() {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
    return __uuidof(Interface);
#pragma clang diagnostic pop
}

std::uint64_t hash_data(const void *data, std::size_t size,
                        std::uint64_t seed) {
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    std::uint64_t hash = seed;

    for (std::size_t index = 0; index < size; ++index) {
        hash ^= bytes[index];
        hash *= 0x100000001b3ull;
    }

    return hash;
}

template <typename T> void release(T *&pointer) {
    if (pointer != nullptr) {
        pointer->Release();
        pointer = nullptr;
    }
}

/** The offscreen framebuffers a capture draws into; they exist from
    capture_begin until capture_end, and only the frames between
    capture_frame_begin and capture_frame_end render into them. */
struct capture_surface {
    ID3D11Texture2D *color = nullptr;
    ID3D11RenderTargetView *target = nullptr;
    ID3D11Texture2D *depth_stencil_texture = nullptr;
    ID3D11DepthStencilView *depth_stencil_view = nullptr;
    ID3D11Texture2D *staging = nullptr;
    int width = 0;
    int height = 0;
    bool active = false;
    bool frame_bound = false;
    bool drawn = false;
};

D3D11_TEXTURE2D_DESC capture_texture_description(int pixel_width,
                                                 int pixel_height) {
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = static_cast<UINT>(pixel_width);
    texture.Height = static_cast<UINT>(pixel_height);
    texture.MipLevels = 1;
    texture.ArraySize = 1;
    texture.SampleDesc.Count = 1;
    return texture;
}

void release_capture(capture_surface &surface) {
    release(surface.target);
    release(surface.depth_stencil_view);
    release(surface.depth_stencil_texture);
    release(surface.staging);
    release(surface.color);
    surface.width = 0;
    surface.height = 0;
    surface.active = false;
    surface.frame_bound = false;
    surface.drawn = false;
}

bool create_capture_color(ID3D11Device *device, capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture =
        capture_texture_description(surface.width, surface.height);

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

bool create_capture_depth_stencil(ID3D11Device *device,
                                  capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture =
        capture_texture_description(surface.width, surface.height);

    texture.Format = DXGI_FORMAT_R24G8_TYPELESS;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(device->CreateTexture2D(&texture, nullptr,
                                       &surface.depth_stencil_texture))) {
        core::log_error(i18n::key::logStencilTextureFailed);
        return false;
    }

    /* The interface frame clears stencil, so the capture target carries the
       same depth-stencil attachment as the window path. */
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

bool create_capture_staging(ID3D11Device *device, capture_surface &surface) {
    D3D11_TEXTURE2D_DESC texture =
        capture_texture_description(surface.width, surface.height);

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

} // namespace

struct d3d11_output::impl {
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    IDXGISwapChain1 *swapchain = nullptr;
    ID3D11RenderTargetView *target = nullptr;
    ID3D11Texture2D *depth_stencil_texture = nullptr;
    ID3D11DepthStencilView *depth_stencil_view = nullptr;
    capture_surface capture;

    bool vsync = false;
    int swapchain_width = 0;
    int swapchain_height = 0;

    UINT adapter_vendor = 0;
    UINT adapter_device = 0;
    UINT adapter_revision = 0;
    unsigned long long adapter_memory = 0;
    char adapter_description[128]{};

    std::string cache_directory;

    std::uint64_t fingerprint() const;

    bool create_device();
    void snapshot_adapter();
    bool create_swapchain(SDL_Window *window);
    void release_targets();
    bool create_depth_stencil(int pixel_width, int pixel_height);
    bool create_targets();
};

std::uint64_t d3d11_output::impl::fingerprint() const {
    std::uint64_t hash = 0xcbf29ce484222325ull;

    hash =
        hash_data(shader_cache_format, std::strlen(shader_cache_format), hash);

    hash = hash_data(shaders::ui_vert_cso, shaders::ui_vert_cso_size, hash);

    hash = hash_data(shaders::ui_cso, shaders::ui_cso_size, hash);

    hash =
        hash_data(adapter_description, std::strlen(adapter_description), hash);

    hash = hash_data(&adapter_vendor, sizeof(adapter_vendor), hash);
    hash = hash_data(&adapter_device, sizeof(adapter_device), hash);
    hash = hash_data(&adapter_revision, sizeof(adapter_revision), hash);
    hash = hash_data(&adapter_memory, sizeof(adapter_memory), hash);

    return hash;
}

void d3d11_output::impl::snapshot_adapter() {
    IDXGIDevice *dxgi_device = nullptr;
    IDXGIAdapter *adapter = nullptr;

    if (FAILED(device->QueryInterface(
            iid_of<IDXGIDevice>(), reinterpret_cast<void **>(&dxgi_device))) ||
        FAILED(dxgi_device->GetAdapter(&adapter))) {
        core::log_warning(i18n::key::logD3dAdapterQueryFailed);

        if (dxgi_device != nullptr) {
            dxgi_device->Release();
        }

        return;
    }

    auto *adapter1 = static_cast<IDXGIAdapter1 *>(adapter);
    DXGI_ADAPTER_DESC1 description;

    if (SUCCEEDED(adapter1->GetDesc1(&description))) {
        adapter_vendor = description.VendorId;
        adapter_device = description.DeviceId;
        adapter_revision = description.Revision;

        adapter_memory =
            static_cast<unsigned long long>(description.DedicatedVideoMemory);

        WideCharToMultiByte(
            CP_UTF8, 0, description.Description, -1, adapter_description,
            static_cast<int>(sizeof(adapter_description)), nullptr, nullptr);

        adapter_description[sizeof(adapter_description) - 1] = '\0';

        core::log_info(i18n::key::logD3dDeviceOn, adapter_description,
                       static_cast<unsigned>(adapter_memory / (1024u * 1024u)));
    }

    adapter->Release();
    dxgi_device->Release();
}

bool d3d11_output::impl::create_device() {
    static const D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_1};
    D3D_FEATURE_LEVEL granted = D3D_FEATURE_LEVEL_9_1;

    IDXGIFactory2 *factory = nullptr;
    IDXGIAdapter1 *best_adapter = nullptr;
    SIZE_T best_memory = 0;

    if (SUCCEEDED(CreateDXGIFactory1(iid_of<IDXGIFactory2>(),
                                     reinterpret_cast<void **>(&factory)))) {
        for (UINT index = 0;; ++index) {
            IDXGIAdapter1 *adapter = nullptr;

            if (factory->EnumAdapters1(index, &adapter) != S_OK) {
                break;
            }

            DXGI_ADAPTER_DESC1 description;

            if (SUCCEEDED(adapter->GetDesc1(&description)) &&
                (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
                description.DedicatedVideoMemory > best_memory) {
                best_memory = description.DedicatedVideoMemory;

                if (best_adapter != nullptr) {
                    best_adapter->Release();
                }

                best_adapter = adapter;

                char name[128]{};

                WideCharToMultiByte(CP_UTF8, 0, description.Description, -1,
                                    name, static_cast<int>(sizeof(name)),
                                    nullptr, nullptr);

                core::log_info(
                    i18n::key::logD3dPreferringAdapter, name,
                    static_cast<unsigned>(best_memory / (1024u * 1024u)));
            } else {
                adapter->Release();
            }
        }
    }

    const D3D_DRIVER_TYPE driver_type = best_adapter != nullptr
                                            ? D3D_DRIVER_TYPE_UNKNOWN
                                            : D3D_DRIVER_TYPE_HARDWARE;

    HRESULT result =
        D3D11CreateDevice(best_adapter, driver_type, nullptr, 0, requested, 1,
                          D3D11_SDK_VERSION, &device, &granted, &context);

    if (best_adapter != nullptr) {
        best_adapter->Release();
    }

    if (FAILED(result)) {
        core::log_info(i18n::key::logD3dWarpFallback);

        result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                                   requested, 1, D3D11_SDK_VERSION, &device,
                                   &granted, &context);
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

    if (FAILED(device->QueryInterface(
            iid_of<IDXGIDevice>(), reinterpret_cast<void **>(&dxgi_device))) ||
        FAILED(dxgi_device->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(iid_of<IDXGIFactory2>(),
                                  reinterpret_cast<void **>(&factory)))) {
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
    description.Width = static_cast<UINT>(width > 0 ? width : 1);
    description.Height = static_cast<UINT>(height > 0 ? height : 1);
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

    release(target);
    release(depth_stencil_view);
    release(depth_stencil_texture);
}

bool d3d11_output::impl::create_depth_stencil(int pixel_width,
                                              int pixel_height) {
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = static_cast<UINT>(pixel_width);
    texture.Height = static_cast<UINT>(pixel_height);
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

    const HRESULT got = swapchain->GetBuffer(
        0, iid_of<ID3D11Texture2D>(), reinterpret_cast<void **>(&texture));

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

    /* The stencil must be measured from the back buffer itself: a stencil
       smaller than the render target makes the device discard every draw.
     */
    const int width = static_cast<int>(back_buffer.Width);
    const int height = static_cast<int>(back_buffer.Height);

    if (!create_depth_stencil(width, height)) {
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

bool d3d11_output::prepare_frame(int pixel_width, int pixel_height) {
    if (impl_->capture.frame_bound) {
        impl_->capture.drawn = true;
        return impl_->capture.target != nullptr;
    }

    if (pixel_width != impl_->swapchain_width ||
        pixel_height != impl_->swapchain_height) {
        impl_->release_targets();

        const HRESULT resized = impl_->swapchain->ResizeBuffers(
            0, static_cast<UINT>(pixel_width), static_cast<UINT>(pixel_height),
            DXGI_FORMAT_UNKNOWN, 0);

        if (FAILED(resized)) {
            core::log_error(i18n::key::logSwapchainResizeFailed);

            return false;
        }

        if (!impl_->create_targets()) {
            return false;
        }

        impl_->swapchain_width = pixel_width;
        impl_->swapchain_height = pixel_height;
    }

    return impl_->target != nullptr;
}

void d3d11_output::clear_frame(int pixel_width, int pixel_height) {
    ID3D11RenderTargetView *render_target_view = render_target();

    if (render_target_view == nullptr) {
        return;
    }

    int width = pixel_width;
    int height = pixel_height;

    if (impl_->capture.frame_bound) {
        width = impl_->capture.width;
        height = impl_->capture.height;
    }

    const D3D11_RECT full{0, 0, static_cast<LONG>(width),
                          static_cast<LONG>(height)};

    impl_->context->RSSetScissorRects(1, &full);
    impl_->context->ClearRenderTargetView(render_target_view, clear_color);

    ID3D11DepthStencilView *depth_stencil = depth_stencil_view();

    if (depth_stencil != nullptr) {
        impl_->context->ClearDepthStencilView(depth_stencil,
                                              D3D11_CLEAR_STENCIL, 0.0f, 0u);
    }
}

void d3d11_output::present() {
    if (impl_->swapchain == nullptr) {
        return;
    }

    impl_->swapchain->Present(impl_->vsync ? 1 : 0, 0);
}

bool d3d11_output::capture_begin(int pixel_width, int pixel_height) {
    if (impl_->device == nullptr) {
        return false;
    }

    if (pixel_width <= 0 || pixel_height <= 0) {
        return false;
    }

    if (pixel_width > max_capture_dimension ||
        pixel_height > max_capture_dimension) {
        core::log_error(
            i18n::key::logTextureExceedsMax, static_cast<unsigned>(pixel_width),
            static_cast<unsigned>(pixel_height), max_capture_dimension);

        return false;
    }

    capture_surface &capture = impl_->capture;

    if (capture.active && impl_->context != nullptr) {
        impl_->context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    release_capture(capture);
    capture.width = pixel_width;
    capture.height = pixel_height;

    if (!create_capture_color(impl_->device, capture) ||
        !create_capture_depth_stencil(impl_->device, capture) ||
        !create_capture_staging(impl_->device, capture)) {
        release_capture(capture);
        return false;
    }

    capture.active = true;
    capture.frame_bound = false;
    return true;
}

bool d3d11_output::capture_frame_begin() {
    capture_surface &capture = impl_->capture;

    if (!capture.active || capture.target == nullptr) {
        return false;
    }

    capture.frame_bound = true;
    return true;
}

void d3d11_output::capture_frame_end() { impl_->capture.frame_bound = false; }

bool d3d11_output::capture_read(std::vector<std::uint8_t> &pixels, int &width,
                                int &height) {
    capture_surface &capture = impl_->capture;

    if (!capture.active || !capture.drawn || impl_->context == nullptr ||
        capture.color == nullptr || capture.staging == nullptr) {
        return false;
    }

    const std::size_t row_bytes = static_cast<std::size_t>(capture.width) * 4u;

    pixels.resize(row_bytes * static_cast<std::size_t>(capture.height));

    impl_->context->OMSetRenderTargets(0, nullptr, nullptr);
    impl_->context->CopyResource(capture.staging, capture.color);

    D3D11_MAPPED_SUBRESOURCE mapped{};

    if (FAILED(impl_->context->Map(capture.staging, 0, D3D11_MAP_READ, 0,
                                   &mapped))) {
        core::log_error(i18n::key::logD3dTextureUpdateFailed,
                        static_cast<unsigned>(capture.width),
                        static_cast<unsigned>(capture.height));

        return false;
    }

    const auto *source = static_cast<const std::uint8_t *>(mapped.pData);

    for (int row = 0; row < capture.height; ++row) {
        std::memcpy(pixels.data() + static_cast<std::size_t>(row) * row_bytes,
                    source + static_cast<std::size_t>(row) * mapped.RowPitch,
                    row_bytes);
    }

    impl_->context->Unmap(capture.staging, 0);

    width = capture.width;
    height = capture.height;
    return true;
}

void d3d11_output::capture_end() {
    capture_surface &capture = impl_->capture;

    if (!capture.active) {
        return;
    }

    if (impl_->context != nullptr) {
        impl_->context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    release_capture(capture);
}

void d3d11_output::target_size(int &pixel_width, int &pixel_height) const {
    if (impl_->capture.frame_bound) {
        pixel_width = impl_->capture.width;
        pixel_height = impl_->capture.height;
        return;
    }

    pixel_width = impl_->swapchain_width;
    pixel_height = impl_->swapchain_height;
}

bool d3d11_output::cache_load() {
    if (impl_->cache_directory.empty()) {
        return false;
    }

    const std::string meta_path =
        platform::file::join(impl_->cache_directory, "d3d11.meta");

    std::string meta;

    try {
        meta = platform::file::read_text(meta_path);
    } catch (const std::runtime_error &) {
        return false;
    }

    const std::uint64_t fingerprint = impl_->fingerprint();
    const std::size_t separator = meta.find(' ');

    return separator != std::string::npos &&
           std::strtoull(meta.c_str() + separator + 1, nullptr, 16) ==
               fingerprint;
}

void d3d11_output::cache_store() {
    if (impl_->cache_directory.empty()) {
        return;
    }

    char meta[64];

    std::snprintf(meta, sizeof(meta), "%s %016llx\n", shader_cache_format,
                  static_cast<unsigned long long>(impl_->fingerprint()));

    const std::string meta_path =
        platform::file::join(impl_->cache_directory, "d3d11.meta");

    platform::file::write_text(meta_path, meta);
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

    release_capture(impl_->capture);
    impl_->release_targets();
}

void d3d11_output::release_device() {
    release(impl_->swapchain);
    release(impl_->context);
    release(impl_->device);
}

} // namespace mano::engine::gpu
