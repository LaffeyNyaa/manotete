#include "manotete/engine/gpu/d3d11_output.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <SDL3/SDL.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>

#include "manotete/engine/core/format.h"
#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/d3d11_capture.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"

#include "locales_embedded.h"
#include "shaders_embedded.h"

#define D3D11_OUTPUT_MAX_CAPTURE_DIMENSION 8192

static const char SHADER_CACHE_FORMAT[] = "manoteted3d11";

static const float CLEAR_COLOR[4] = {0.086F, 0.071F, 0.122F, 1.0F};

struct mano_d3d11_output {
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    IDXGISwapChain1 *swapchain;
    ID3D11RenderTargetView *target;
    ID3D11Texture2D *depth_stencil_texture;
    ID3D11DepthStencilView *depth_stencil_view;
    mano_d3d11_capture_surface_t *capture;

    bool vsync;
    int swapchain_width;
    int swapchain_height;

    UINT adapter_vendor;
    UINT adapter_device;
    UINT adapter_revision;
    unsigned long long adapter_memory;
    char adapter_description[128];

    char *cache_directory;
};

static void log_error_key(const char *key) {
    mano_log_message(MANO_LOG_LEVEL_ERROR, key);
}

static void log_hex(mano_log_level_t level, const char *key, HRESULT result) {
    mano_log_message_args(level, key, (unsigned int)result);
}

// Copies the UTF-8 form of a wide adapter name into `out`, truncating when it
// does not fit and always leaving the terminator, so the description is a C
// string the cache fingerprint can hash.
static void narrow_wide(const wchar_t *wide, char *out, size_t out_size) {
    if (out_size == 0U) {
        return;
    }

    out[0] = '\0';

    const int needed =
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);

    if (needed <= 0) {
        return;
    }

    char *scratch = calloc((size_t)needed, 1U);

    if (scratch == NULL) {
        return;
    }

    if (WideCharToMultiByte(CP_UTF8, 0, wide, -1, scratch, needed, NULL, NULL) >
        0) {
        size_t copied = strlen(scratch);

        if (copied >= out_size) {
            copied = out_size - 1U;
        }

        memcpy(out, scratch, copied);
        out[copied] = '\0';
    }

    free(scratch);
}

static uint64_t fingerprint(const mano_d3d11_output_t *output) {
    uint64_t hash = mano_hash_fnv1a_bytes(SHADER_CACHE_FORMAT,
                                          sizeof(SHADER_CACHE_FORMAT) - 1U,
                                          MANO_HASH_FNV1A_OFFSET);

    hash = mano_hash_fnv1a_bytes(mano_engine_shaders_ui_vert_cso,
                                 (size_t)mano_engine_shaders_ui_vert_cso_size,
                                 hash);

    hash = mano_hash_fnv1a_bytes(mano_engine_shaders_ui_cso,
                                 (size_t)mano_engine_shaders_ui_cso_size, hash);

    hash = mano_hash_fnv1a_bytes(output->adapter_description,
                                 strlen(output->adapter_description), hash);

    hash = mano_hash_fnv1a_bytes(&output->adapter_vendor,
                                 sizeof(output->adapter_vendor), hash);

    hash = mano_hash_fnv1a_bytes(&output->adapter_device,
                                 sizeof(output->adapter_device), hash);

    hash = mano_hash_fnv1a_bytes(&output->adapter_revision,
                                 sizeof(output->adapter_revision), hash);

    hash = mano_hash_fnv1a_bytes(&output->adapter_memory,
                                 sizeof(output->adapter_memory), hash);

    return hash;
}

static void snapshot_adapter(mano_d3d11_output_t *output) {
    IDXGIDevice *dxgi_device = NULL;
    IDXGIAdapter *adapter = NULL;

    if (FAILED(output->device->lpVtbl->QueryInterface(
            output->device, &IID_IDXGIDevice,
            MANO_D3D11_COM_OUT(&dxgi_device))) ||
        FAILED(dxgi_device->lpVtbl->GetAdapter(dxgi_device, &adapter))) {
        mano_log_message(MANO_LOG_LEVEL_WARNING,
                         mano_i18n_embedded_key_logD3dAdapterQueryFailed);

        MANO_D3D11_RELEASE(dxgi_device);
        return;
    }

    IDXGIAdapter1 *adapter1 = NULL;

    if (FAILED(adapter->lpVtbl->QueryInterface(
            adapter, &IID_IDXGIAdapter1, MANO_D3D11_COM_OUT(&adapter1)))) {
        MANO_D3D11_RELEASE(adapter);
        MANO_D3D11_RELEASE(dxgi_device);
        return;
    }

    DXGI_ADAPTER_DESC1 description;
    memset(&description, 0, sizeof(description));

    if (SUCCEEDED(adapter1->lpVtbl->GetDesc1(adapter1, &description))) {
        output->adapter_vendor = description.VendorId;
        output->adapter_device = description.DeviceId;
        output->adapter_revision = description.Revision;

        output->adapter_memory =
            (unsigned long long)description.DedicatedVideoMemory;

        narrow_wide(description.Description, output->adapter_description,
                    sizeof(output->adapter_description));

        mano_log_message_args(
            MANO_LOG_LEVEL_INFO, mano_i18n_embedded_key_logD3dDeviceOn,
            output->adapter_description,
            (unsigned int)(output->adapter_memory / (1024ULL * 1024ULL)));
    }

    MANO_D3D11_RELEASE(adapter1);
    MANO_D3D11_RELEASE(adapter);
    MANO_D3D11_RELEASE(dxgi_device);
}

static bool create_device(mano_d3d11_output_t *output) {
    static const D3D_FEATURE_LEVEL REQUESTED[] = {D3D_FEATURE_LEVEL_11_1};

    D3D_FEATURE_LEVEL granted = D3D_FEATURE_LEVEL_9_1;
    IDXGIFactory2 *factory = NULL;
    IDXGIAdapter1 *best_adapter = NULL;
    SIZE_T best_memory = 0U;

    if (SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory2,
                                     MANO_D3D11_COM_OUT(&factory)))) {
        for (UINT index = 0U;; ++index) {
            IDXGIAdapter1 *adapter = NULL;

            if (factory->lpVtbl->EnumAdapters1(factory, index, &adapter) !=
                S_OK) {
                break;
            }

            DXGI_ADAPTER_DESC1 description;
            memset(&description, 0, sizeof(description));

            if (SUCCEEDED(adapter->lpVtbl->GetDesc1(adapter, &description)) &&
                (description.Flags & (UINT)DXGI_ADAPTER_FLAG_SOFTWARE) == 0U &&
                description.DedicatedVideoMemory > best_memory) {
                best_memory = description.DedicatedVideoMemory;
                MANO_D3D11_RELEASE(best_adapter);
                best_adapter = adapter;

                char name[128];
                narrow_wide(description.Description, name, sizeof(name));

                mano_log_message_args(
                    MANO_LOG_LEVEL_INFO,
                    mano_i18n_embedded_key_logD3dPreferringAdapter, name,
                    (unsigned int)(best_memory / (1024ULL * 1024ULL)));
            } else {
                MANO_D3D11_RELEASE(adapter);
            }
        }
    } else {
        mano_log_message(MANO_LOG_LEVEL_WARNING,
                         mano_i18n_embedded_key_logDxgiFactoryQueryFailed);
    }

    const D3D_DRIVER_TYPE driver_type = best_adapter != NULL
                                            ? D3D_DRIVER_TYPE_UNKNOWN
                                            : D3D_DRIVER_TYPE_HARDWARE;

    HRESULT result = D3D11CreateDevice(
        (IDXGIAdapter *)best_adapter, driver_type, NULL, 0U, REQUESTED,
        (UINT)(sizeof(REQUESTED) / sizeof(REQUESTED[0])), D3D11_SDK_VERSION,
        &output->device, &granted, &output->context);

    MANO_D3D11_RELEASE(best_adapter);

    if (FAILED(result)) {
        mano_log_message(MANO_LOG_LEVEL_INFO,
                         mano_i18n_embedded_key_logD3dWarpFallback);

        result = D3D11CreateDevice(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, 0U, REQUESTED,
            (UINT)(sizeof(REQUESTED) / sizeof(REQUESTED[0])), D3D11_SDK_VERSION,
            &output->device, &granted, &output->context);
    }

    MANO_D3D11_RELEASE(factory);

    if (FAILED(result) || granted < D3D_FEATURE_LEVEL_11_1) {
        MANO_D3D11_RELEASE(output->context);
        MANO_D3D11_RELEASE(output->device);
        return false;
    }

    snapshot_adapter(output);
    return true;
}

static bool create_swapchain(mano_d3d11_output_t *output, SDL_Window *window) {
    HWND window_handle =
        (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                     SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);

    if (window_handle == NULL) {
        log_error_key(mano_i18n_embedded_key_logWin32HandleQueryFailed);
        return false;
    }

    IDXGIDevice *dxgi_device = NULL;
    IDXGIAdapter *adapter = NULL;
    IDXGIFactory2 *factory = NULL;

    if (FAILED(output->device->lpVtbl->QueryInterface(
            output->device, &IID_IDXGIDevice,
            MANO_D3D11_COM_OUT(&dxgi_device))) ||
        FAILED(dxgi_device->lpVtbl->GetAdapter(dxgi_device, &adapter)) ||
        FAILED(adapter->lpVtbl->GetParent(adapter, &IID_IDXGIFactory2,
                                          MANO_D3D11_COM_OUT(&factory)))) {
        log_error_key(mano_i18n_embedded_key_logDxgiFactoryQueryFailed);
        MANO_D3D11_RELEASE(factory);
        MANO_D3D11_RELEASE(adapter);
        MANO_D3D11_RELEASE(dxgi_device);
        return false;
    }

    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);

    DXGI_SWAP_CHAIN_DESC1 description;
    memset(&description, 0, sizeof(description));
    description.Width = (UINT)(width > 1 ? width : 1);
    description.Height = (UINT)(height > 1 ? height : 1);
    description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1U;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = 2U;
    description.Scaling = DXGI_SCALING_STRETCH;
    description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    description.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

    const HRESULT result = factory->lpVtbl->CreateSwapChainForHwnd(
        factory, (IUnknown *)output->device, window_handle, &description, NULL,
        NULL, &output->swapchain);

    if (SUCCEEDED(result)) {
        (void)factory->lpVtbl->MakeWindowAssociation(
            factory, window_handle, DXGI_MWA_NO_WINDOW_CHANGES);
    } else {
        log_hex(MANO_LOG_LEVEL_ERROR,
                mano_i18n_embedded_key_logSwapchainCreateFailed, result);
    }

    MANO_D3D11_RELEASE(factory);
    MANO_D3D11_RELEASE(adapter);
    MANO_D3D11_RELEASE(dxgi_device);
    return SUCCEEDED(result);
}

static void release_targets(mano_d3d11_output_t *output) {
    if (output->context != NULL) {
        output->context->lpVtbl->OMSetRenderTargets(output->context, 0U, NULL,
                                                    NULL);
    }

    MANO_D3D11_RELEASE(output->target);
    MANO_D3D11_RELEASE(output->depth_stencil_view);
    MANO_D3D11_RELEASE(output->depth_stencil_texture);
}

static bool create_depth_stencil(mano_d3d11_output_t *output,
                                 mano_pixel_size_t size) {
    D3D11_TEXTURE2D_DESC texture;
    memset(&texture, 0, sizeof(texture));
    texture.Width = (UINT)size.width;
    texture.Height = (UINT)size.height;
    texture.MipLevels = 1U;
    texture.ArraySize = 1U;
    texture.Format = DXGI_FORMAT_R24G8_TYPELESS;
    texture.SampleDesc.Count = 1U;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(output->device->lpVtbl->CreateTexture2D(
            output->device, &texture, NULL, &output->depth_stencil_texture))) {
        log_error_key(mano_i18n_embedded_key_logStencilTextureFailed);
        return false;
    }

    D3D11_DEPTH_STENCIL_VIEW_DESC view;
    memset(&view, 0, sizeof(view));
    view.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;

    if (FAILED(output->device->lpVtbl->CreateDepthStencilView(
            output->device, (ID3D11Resource *)output->depth_stencil_texture,
            &view, &output->depth_stencil_view))) {
        log_error_key(mano_i18n_embedded_key_logDepthStencilViewFailed);
        return false;
    }

    return true;
}

static bool create_targets(mano_d3d11_output_t *output) {
    ID3D11Texture2D *texture = NULL;

    const HRESULT got = output->swapchain->lpVtbl->GetBuffer(
        output->swapchain, 0U, &IID_ID3D11Texture2D,
        MANO_D3D11_COM_OUT(&texture));

    if (FAILED(got)) {
        log_hex(MANO_LOG_LEVEL_ERROR,
                mano_i18n_embedded_key_logSwapchainGetBufferFailed, got);

        release_targets(output);
        return false;
    }

    D3D11_TEXTURE2D_DESC back_buffer;
    memset(&back_buffer, 0, sizeof(back_buffer));
    texture->lpVtbl->GetDesc(texture, &back_buffer);

    const HRESULT result = output->device->lpVtbl->CreateRenderTargetView(
        output->device, (ID3D11Resource *)texture, NULL, &output->target);

    MANO_D3D11_RELEASE(texture);

    if (FAILED(result)) {
        log_hex(MANO_LOG_LEVEL_ERROR,
                mano_i18n_embedded_key_logRenderTargetViewFailed, result);

        release_targets(output);
        return false;
    }

    // The stencil must be measured from the back buffer itself: a stencil
    // smaller than the render target makes the device discard every draw.
    const mano_pixel_size_t size = {.width = (int)back_buffer.Width,
                                    .height = (int)back_buffer.Height};

    if (!create_depth_stencil(output, size)) {
        release_targets(output);
        return false;
    }

    return true;
}

static void release_device(mano_d3d11_output_t *output) {
    MANO_D3D11_RELEASE(output->swapchain);
    MANO_D3D11_RELEASE(output->context);
    MANO_D3D11_RELEASE(output->device);
}

mano_d3d11_output_t *mano_d3d11_output_create(void) {
    mano_d3d11_output_t *output = calloc(1U, sizeof(mano_d3d11_output_t));

    if (output == NULL) {
        return NULL;
    }

    output->capture = mano_d3d11_capture_surface_create();

    if (output->capture == NULL) {
        mano_d3d11_output_destroy(output);
        return NULL;
    }

    return output;
}

void mano_d3d11_output_destroy(mano_d3d11_output_t *output) {
    if (output == NULL) {
        return;
    }

    mano_d3d11_output_unbind_frame(output);
    mano_d3d11_output_release_device(output);
    mano_d3d11_capture_surface_destroy(output->capture);
    free(output->cache_directory);
    free(output);
}

mano_status_t mano_d3d11_output_initialize(mano_d3d11_output_t *output,
                                           SDL_Window *window, bool vsync) {
    if (output == NULL || window == NULL) {
        return MANO_ERR_INVALID;
    }

    output->vsync = vsync;

    const mano_text_result_t directory = mano_shader_cache_directory();

    free(output->cache_directory);

    output->cache_directory =
        directory.status == MANO_OK ? directory.text : NULL;

    if (!create_device(output)) {
        log_error_key(mano_i18n_embedded_key_logD3dDeviceCreateFailed);
        return MANO_ERR_STATE;
    }

    if (!create_swapchain(output, window)) {
        log_error_key(mano_i18n_embedded_key_logSwapchainUnavailable);
        return MANO_ERR_STATE;
    }

    SDL_GetWindowSizeInPixels(window, &output->swapchain_width,
                              &output->swapchain_height);

    if (!create_targets(output)) {
        log_error_key(mano_i18n_embedded_key_logRenderTargetViewsFailed);
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

mano_status_t mano_d3d11_output_prepare_frame(mano_d3d11_output_t *output,
                                              mano_pixel_size_t surface) {
    if (output == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mano_d3d11_capture_surface_frame_bound(output->capture)) {
        mano_d3d11_capture_surface_mark_drawn(output->capture, true);
        return mano_d3d11_capture_surface_target(output->capture) != NULL
                   ? MANO_OK
                   : MANO_ERR_STATE;
    }

    if (surface.width != output->swapchain_width ||
        surface.height != output->swapchain_height) {
        release_targets(output);

        if (output->swapchain == NULL) {
            return MANO_ERR_STATE;
        }

        const HRESULT resized = output->swapchain->lpVtbl->ResizeBuffers(
            output->swapchain, 0U, (UINT)surface.width, (UINT)surface.height,
            DXGI_FORMAT_UNKNOWN, 0U);

        if (FAILED(resized)) {
            log_error_key(mano_i18n_embedded_key_logSwapchainResizeFailed);
            return MANO_ERR_STATE;
        }

        if (!create_targets(output)) {
            return MANO_ERR_STATE;
        }

        output->swapchain_width = surface.width;
        output->swapchain_height = surface.height;
    }

    return output->target != NULL ? MANO_OK : MANO_ERR_STATE;
}

void mano_d3d11_output_clear_frame(mano_d3d11_output_t *output,
                                   mano_pixel_size_t size) {
    if (output == NULL || output->context == NULL) {
        return;
    }

    ID3D11RenderTargetView *render_target_view =
        mano_d3d11_output_render_target(output);

    if (render_target_view == NULL) {
        return;
    }

    mano_pixel_size_t extent = size;

    if (mano_d3d11_capture_surface_frame_bound(output->capture)) {
        extent = mano_d3d11_capture_surface_size(output->capture);
    }

    const D3D11_RECT full = {.left = 0,
                             .top = 0,
                             .right = (LONG)extent.width,
                             .bottom = (LONG)extent.height};

    output->context->lpVtbl->RSSetScissorRects(output->context, 1U, &full);

    output->context->lpVtbl->ClearRenderTargetView(
        output->context, render_target_view, CLEAR_COLOR);

    ID3D11DepthStencilView *depth_stencil =
        mano_d3d11_output_depth_stencil_view(output);

    if (depth_stencil != NULL) {
        output->context->lpVtbl->ClearDepthStencilView(
            output->context, depth_stencil, D3D11_CLEAR_STENCIL, 0.0F, 0U);
    }
}

void mano_d3d11_output_present(mano_d3d11_output_t *output) {
    if (output == NULL || output->swapchain == NULL) {
        return;
    }

    (void)output->swapchain->lpVtbl->Present(output->swapchain,
                                             output->vsync ? 1U : 0U, 0U);
}

mano_status_t mano_d3d11_output_capture_begin(mano_d3d11_output_t *output,
                                              mano_pixel_size_t surface) {
    if (output == NULL || output->device == NULL) {
        return MANO_ERR_STATE;
    }

    if (surface.width <= 0 || surface.height <= 0) {
        return MANO_ERR_INVALID;
    }

    if (surface.width > D3D11_OUTPUT_MAX_CAPTURE_DIMENSION ||
        surface.height > D3D11_OUTPUT_MAX_CAPTURE_DIMENSION) {
        // The template ends in %d, so the limit travels as an int.
        mano_log_message_args(
            MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logTextureExceedsMax,
            (unsigned int)surface.width, (unsigned int)surface.height,
            D3D11_OUTPUT_MAX_CAPTURE_DIMENSION);

        return MANO_ERR_RANGE;
    }

    return mano_d3d11_capture_surface_begin(output->capture, output->device,
                                            output->context, surface);
}

mano_status_t
mano_d3d11_output_capture_frame_begin(mano_d3d11_output_t *output) {
    if (output == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_d3d11_capture_surface_frame_begin(output->capture);
}

void mano_d3d11_output_capture_frame_end(mano_d3d11_output_t *output) {
    if (output == NULL) {
        return;
    }

    mano_d3d11_capture_surface_frame_end(output->capture);
}

mano_bytes_result_t mano_d3d11_output_capture_read(mano_d3d11_output_t *output,
                                                   mano_pixel_size_t *surface) {
    const mano_bytes_result_t invalid = {MANO_ERR_INVALID, NULL, 0U};

    if (output == NULL || surface == NULL) {
        return invalid;
    }

    return mano_d3d11_capture_surface_read(output->capture, output->context,
                                           surface);
}

void mano_d3d11_output_capture_end(mano_d3d11_output_t *output) {
    if (output == NULL) {
        return;
    }

    mano_d3d11_capture_surface_end(output->capture, output->context);
}

ID3D11Device *mano_d3d11_output_device(const mano_d3d11_output_t *output) {
    return output == NULL ? NULL : output->device;
}

ID3D11DeviceContext *
mano_d3d11_output_context(const mano_d3d11_output_t *output) {
    return output == NULL ? NULL : output->context;
}

ID3D11RenderTargetView *
mano_d3d11_output_render_target(const mano_d3d11_output_t *output) {
    if (output == NULL) {
        return NULL;
    }

    if (mano_d3d11_capture_surface_frame_bound(output->capture)) {
        return mano_d3d11_capture_surface_target(output->capture);
    }

    return output->target;
}

ID3D11DepthStencilView *
mano_d3d11_output_depth_stencil_view(const mano_d3d11_output_t *output) {
    if (output == NULL) {
        return NULL;
    }

    if (mano_d3d11_capture_surface_frame_bound(output->capture)) {
        return mano_d3d11_capture_surface_depth_stencil_view(output->capture);
    }

    return output->depth_stencil_view;
}

mano_pixel_size_t
mano_d3d11_output_target_size(const mano_d3d11_output_t *output) {
    if (output == NULL) {
        const mano_pixel_size_t zero = {.width = 0, .height = 0};
        return zero;
    }

    if (mano_d3d11_capture_surface_frame_bound(output->capture)) {
        return mano_d3d11_capture_surface_size(output->capture);
    }

    const mano_pixel_size_t size = {.width = output->swapchain_width,
                                    .height = output->swapchain_height};

    return size;
}

mano_status_t mano_d3d11_output_cache_load(mano_d3d11_output_t *output) {
    if (output == NULL || output->cache_directory == NULL ||
        output->cache_directory[0] == '\0') {
        return MANO_ERR_INVALID;
    }

    const size_t directory_size = strlen(output->cache_directory);

    const mano_text_result_t meta_path =
        mano_file_join(output->cache_directory, directory_size, "d3d11.meta",
                       sizeof("d3d11.meta") - 1U);

    if (meta_path.status != MANO_OK) {
        return meta_path.status;
    }

    const mano_text_result_t meta =
        mano_file_io_read_text(meta_path.text, strlen(meta_path.text));

    free(meta_path.text);

    if (meta.status != MANO_OK) {
        free(meta.text);
        return MANO_ERR_NOT_FOUND;
    }

    const char *separator = strchr(meta.text, ' ');
    bool matches = false;

    if (separator != NULL) {
        const uint64_t stored = strtoull(separator + 1, NULL, 16);
        matches = stored == fingerprint(output);
    }

    free(meta.text);
    return matches ? MANO_OK : MANO_ERR_NOT_FOUND;
}

void mano_d3d11_output_cache_store(mano_d3d11_output_t *output) {
    if (output == NULL || output->cache_directory == NULL ||
        output->cache_directory[0] == '\0') {
        return;
    }

    const uint64_t identity = fingerprint(output);

    const mano_text_result_t meta = mano_format_render(
        "%s %08x%08x\n", SHADER_CACHE_FORMAT, (unsigned int)(identity >> 32),
        (unsigned int)(identity & 0xFFFFFFFFU));

    if (meta.status != MANO_OK || meta.text == NULL) {
        free(meta.text);
        return;
    }

    const mano_text_result_t meta_path =
        mano_file_join(output->cache_directory, strlen(output->cache_directory),
                       "d3d11.meta", sizeof("d3d11.meta") - 1U);

    if (meta_path.status == MANO_OK && meta_path.text != NULL) {
        (void)mano_file_io_write_text(meta_path.text, strlen(meta_path.text),
                                      meta.text, strlen(meta.text));
    }

    free(meta_path.text);
    free(meta.text);
}

void mano_d3d11_output_unbind_frame(mano_d3d11_output_t *output) {
    if (output == NULL) {
        return;
    }

    if (output->context != NULL) {
        output->context->lpVtbl->ClearState(output->context);
    }

    mano_d3d11_capture_surface_release(output->capture);
    release_targets(output);
}

void mano_d3d11_output_release_device(mano_d3d11_output_t *output) {
    if (output == NULL) {
        return;
    }

    release_device(output);
}

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_output_stub;

#endif
