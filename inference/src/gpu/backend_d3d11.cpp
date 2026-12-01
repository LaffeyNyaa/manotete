#include "mano/inference/gpu/backend.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

#define INITGUID
#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>

namespace mano::inference::gpu {
namespace {

struct d3d11_buffer {
    ID3D11Buffer *buffer;
    ID3D11UnorderedAccessView *uav;
    ID3D11ShaderResourceView *srv;
};

struct d3d11 {
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    ID3D11Buffer *params;
    ID3D11Buffer *staging;
    std::size_t staging_bytes;
    std::size_t adapter_total;
    char adapter_description[128];
    UINT adapter_vendor;
    UINT adapter_device;
    UINT adapter_revision;
    unsigned long long adapter_memory;
};

const D3D_FEATURE_LEVEL feature_levels[] = {
    D3D_FEATURE_LEVEL_11_1,
};

constexpr std::size_t staging_granularity = 1u << 16;

template <typename Interface> const IID &iid_of() {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
    return __uuidof(Interface);
#pragma clang diagnostic pop
}

bool snapshot_adapter(d3d11 *d3d) {
    IDXGIDevice *device = nullptr;
    IDXGIAdapter *adapter = nullptr;
    IDXGIAdapter1 *adapter1 = nullptr;
    DXGI_ADAPTER_DESC1 desc;
    std::memset(&desc, 0, sizeof(desc));

    if (SUCCEEDED(d3d->device->QueryInterface(
            iid_of<IDXGIDevice>(), reinterpret_cast<void **>(&device))) &&
        SUCCEEDED(device->GetAdapter(&adapter)) &&
        SUCCEEDED(adapter->QueryInterface(
            iid_of<IDXGIAdapter1>(), reinterpret_cast<void **>(&adapter1))) &&
        SUCCEEDED(adapter1->GetDesc1(&desc))) {
        d3d->adapter_total = desc.DedicatedVideoMemory;
        d3d->adapter_vendor = desc.VendorId;
        d3d->adapter_device = desc.DeviceId;
        d3d->adapter_revision = desc.Revision;
        d3d->adapter_memory = desc.DedicatedVideoMemory;

        WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1,
                            d3d->adapter_description,
                            static_cast<int>(sizeof(d3d->adapter_description)),
                            nullptr, nullptr);

        d3d->adapter_description[sizeof(d3d->adapter_description) - 1] = '\0';
    }

    if (adapter1 != nullptr) {
        adapter1->Release();
    }

    if (adapter != nullptr) {
        adapter->Release();
    }

    if (device != nullptr) {
        device->Release();
    }

    return d3d->adapter_total != 0;
}

bool pick_adapter(IDXGIFactory1 *factory, IDXGIAdapter1 **out_adapter) {
    IDXGIAdapter1 *best = nullptr;
    SIZE_T best_memory = 0;

    for (UINT i = 0;; ++i) {
        IDXGIAdapter1 *adapter = nullptr;

        if (factory->EnumAdapters1(i, &adapter) != S_OK) {
            break;
        }

        DXGI_ADAPTER_DESC1 desc;

        if (SUCCEEDED(adapter->GetDesc1(&desc)) &&
            (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
            desc.DedicatedVideoMemory > best_memory) {
            if (best != nullptr) {
                best->Release();
            }

            best = adapter;
            best_memory = desc.DedicatedVideoMemory;
        } else {
            adapter->Release();
        }
    }

    *out_adapter = best;
    return best != nullptr;
}

bool create_context(d3d11 *d3d) {
    IDXGIFactory1 *factory = nullptr;
    IDXGIAdapter1 *adapter = nullptr;
    D3D_FEATURE_LEVEL granted = D3D_FEATURE_LEVEL(0);
    bool ok = false;

    if (SUCCEEDED(CreateDXGIFactory1(iid_of<IDXGIFactory1>(),
                                     reinterpret_cast<void **>(&factory))) &&
        pick_adapter(factory, &adapter) &&
        SUCCEEDED(D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                    0, feature_levels, 1, D3D11_SDK_VERSION,
                                    &d3d->device, &granted, &d3d->context)) &&
        granted >= D3D_FEATURE_LEVEL_11_1) {
        ok = true;
    }

    if (!ok && d3d->context != nullptr) {
        d3d->context->Release();
        d3d->context = nullptr;
    }

    if (!ok && d3d->device != nullptr) {
        d3d->device->Release();
        d3d->device = nullptr;
    }

    if (adapter != nullptr) {
        adapter->Release();
    }

    if (factory != nullptr) {
        factory->Release();
    }

    if (!ok &&
        SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                                    feature_levels, 1, D3D11_SDK_VERSION,
                                    &d3d->device, &granted, &d3d->context)) &&
        granted >= D3D_FEATURE_LEVEL_11_1) {
        ok = true;
    }

    if (!ok && d3d->context != nullptr) {
        d3d->context->Release();
        d3d->context = nullptr;
    }

    if (!ok && d3d->device != nullptr) {
        d3d->device->Release();
        d3d->device = nullptr;
    }

    if (d3d->device == nullptr || d3d->context == nullptr) {
        return false;
    }

    snapshot_adapter(d3d);

    D3D11_BUFFER_DESC params;
    std::memset(&params, 0, sizeof(params));
    params.ByteWidth = 64;
    params.Usage = D3D11_USAGE_DYNAMIC;
    params.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    params.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(d3d->device->CreateBuffer(&params, nullptr, &d3d->params))) {
        d3d->context->Release();
        d3d->device->Release();
        d3d->context = nullptr;
        d3d->device = nullptr;
        return false;
    }

    return true;
}

bool backend_create(backend_state *state) {
    auto *d3d = new (std::nothrow) d3d11();

    if (d3d == nullptr) {
        return false;
    }

    if (!create_context(d3d)) {
        delete d3d;
        return false;
    }

    state->platform = d3d;
    return true;
}

void backend_destroy(backend_state *state) {
    auto *d3d = static_cast<d3d11 *>(state->platform);

    if (d3d == nullptr) {
        return;
    }

    if (d3d->params != nullptr) {
        d3d->params->Release();
    }

    if (d3d->staging != nullptr) {
        d3d->staging->Release();
    }

    if (d3d->context != nullptr) {
        d3d->context->Release();
    }

    if (d3d->device != nullptr) {
        d3d->device->Release();
    }

    delete d3d;
    state->platform = nullptr;
}

bool device_alive(const d3d11 *d3d) {
    return d3d != nullptr && d3d->device != nullptr &&
           d3d->context != nullptr &&
           SUCCEEDED(d3d->device->GetDeviceRemovedReason());
}

bool make_uav(d3d11 *d3d, ID3D11Buffer *resource, UINT num_elements,
              ID3D11UnorderedAccessView **out) {
    D3D11_UNORDERED_ACCESS_VIEW_DESC view;
    std::memset(&view, 0, sizeof(view));
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    view.Buffer.FirstElement = 0;
    view.Buffer.NumElements = num_elements;
    view.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;

    return SUCCEEDED(
        d3d->device->CreateUnorderedAccessView(resource, &view, out));
}

bool make_srv(d3d11 *d3d, ID3D11Buffer *resource, UINT num_elements,
              ID3D11ShaderResourceView **out) {
    D3D11_SHADER_RESOURCE_VIEW_DESC view;
    std::memset(&view, 0, sizeof(view));
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    view.BufferEx.FirstElement = 0;
    view.BufferEx.NumElements = num_elements;
    view.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;

    return SUCCEEDED(
        d3d->device->CreateShaderResourceView(resource, &view, out));
}

bool buffer_create(backend_state *state, buffer *record) {
    auto *d3d = static_cast<d3d11 *>(state->platform);

    if (!device_alive(d3d)) {
        return false;
    }

    auto *buffer = new (std::nothrow) d3d11_buffer();

    if (buffer == nullptr) {
        return false;
    }

    D3D11_BUFFER_DESC desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.ByteWidth = static_cast<UINT>(record->bytes);
    desc.Usage = D3D11_USAGE_DEFAULT;

    desc.BindFlags = record->weight ? D3D11_BIND_SHADER_RESOURCE
                                    : D3D11_BIND_UNORDERED_ACCESS;

    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;

    const bool ok =
        SUCCEEDED(d3d->device->CreateBuffer(&desc, nullptr, &buffer->buffer)) &&
        (record->weight
             ? make_srv(d3d, buffer->buffer, desc.ByteWidth / 4, &buffer->srv)
             : make_uav(d3d, buffer->buffer, desc.ByteWidth / 4, &buffer->uav));

    if (!ok) {
        if (buffer->buffer != nullptr) {
            buffer->buffer->Release();
        }

        delete buffer;
        return false;
    }

    record->backend = buffer;
    return true;
}

void buffer_destroy(backend_state *state, buffer *record) {
    (void)state;
    auto *buffer = static_cast<d3d11_buffer *>(record->backend);

    if (buffer == nullptr) {
        return;
    }

    if (buffer->uav != nullptr) {
        buffer->uav->Release();
    }

    if (buffer->srv != nullptr) {
        buffer->srv->Release();
    }

    buffer->buffer->Release();
    delete buffer;
    record->backend = nullptr;
}

bool buffer_upload(backend_state *state, const buffer *record, const void *data,
                   std::size_t bytes, std::size_t offset) {
    auto *d3d = static_cast<d3d11 *>(state->platform);
    const auto *buffer = static_cast<const d3d11_buffer *>(record->backend);

    if (!device_alive(d3d) || buffer == nullptr || buffer->buffer == nullptr ||
        data == nullptr || bytes == 0) {
        return false;
    }

    D3D11_BUFFER_DESC current;
    buffer->buffer->GetDesc(&current);

    if (offset > current.ByteWidth || bytes > current.ByteWidth - offset) {
        return false;
    }

    if (offset == 0 && bytes == record->bytes) {
        d3d->context->UpdateSubresource(buffer->buffer, 0, nullptr, data, 0, 0);
        return device_alive(d3d);
    }

    D3D11_BOX box;
    box.left = static_cast<UINT>(offset);
    box.right = static_cast<UINT>(offset + bytes);
    box.top = 0;
    box.bottom = 1;
    box.front = 0;
    box.back = 1;
    d3d->context->UpdateSubresource(buffer->buffer, 0, &box, data, 0, 0);

    return device_alive(d3d);
}

bool ensure_staging(d3d11 *d3d, std::size_t bytes) {
    if (d3d->staging != nullptr && d3d->staging_bytes >= bytes) {
        return true;
    }

    if (d3d->staging != nullptr) {
        d3d->staging->Release();
        d3d->staging = nullptr;
        d3d->staging_bytes = 0;
    }

    const std::size_t rounded =
        (bytes + staging_granularity - 1) & ~(staging_granularity - 1);

    D3D11_BUFFER_DESC desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.ByteWidth = static_cast<UINT>(rounded);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    ID3D11Buffer *staging = nullptr;

    if (FAILED(d3d->device->CreateBuffer(&desc, nullptr, &staging))) {
        return false;
    }

    d3d->staging = staging;
    d3d->staging_bytes = rounded;
    return true;
}

bool buffer_download(backend_state *state, const buffer *record, void *data,
                     std::size_t bytes, std::size_t offset) {
    auto *d3d = static_cast<d3d11 *>(state->platform);
    const auto *buffer = static_cast<const d3d11_buffer *>(record->backend);

    if (!device_alive(d3d) || buffer == nullptr || buffer->buffer == nullptr ||
        data == nullptr || bytes == 0) {
        return false;
    }

    D3D11_BUFFER_DESC current;
    buffer->buffer->GetDesc(&current);

    if (offset > current.ByteWidth || bytes > current.ByteWidth - offset) {
        return false;
    }

    if (!ensure_staging(d3d, bytes)) {
        return false;
    }

    D3D11_BOX copy_box;
    copy_box.left = static_cast<UINT>(offset);
    copy_box.right = static_cast<UINT>(offset + bytes);
    copy_box.top = 0;
    copy_box.bottom = 1;
    copy_box.front = 0;
    copy_box.back = 1;

    d3d->context->CopySubresourceRegion(d3d->staging, 0, 0, 0, 0,
                                        buffer->buffer, 0, &copy_box);

    d3d->context->Flush();

    D3D11_MAPPED_SUBRESOURCE mapped;
    std::memset(&mapped, 0, sizeof(mapped));

    if (FAILED(
            d3d->context->Map(d3d->staging, 0, D3D11_MAP_READ, 0, &mapped)) ||
        mapped.pData == nullptr) {
        return false;
    }

    std::memcpy(data, mapped.pData, bytes);
    d3d->context->Unmap(d3d->staging, 0);

    return true;
}

bool kernel_compile(backend_state *state, const char *name, const void *code,
                    std::size_t size, void **out_kernel) {
    auto *d3d = static_cast<d3d11 *>(state->platform);
    (void)name;

    if (!device_alive(d3d) || code == nullptr || out_kernel == nullptr) {
        return false;
    }

    ID3D11ComputeShader *shader = nullptr;

    if (FAILED(
            d3d->device->CreateComputeShader(code, size, nullptr, &shader))) {
        return false;
    }

    *out_kernel = shader;
    return true;
}

void kernel_destroy(backend_state *state, void *kernel) {
    (void)state;

    if (kernel == nullptr) {
        return;
    }

    static_cast<ID3D11ComputeShader *>(kernel)->Release();
}

bool dispatch(backend_state *state, void *kernel, std::uint32_t gx,
              std::uint32_t gy, std::uint32_t gz, const param_block *params,
              const binding_ref *refs, std::size_t count) {
    static ID3D11UnorderedAccessView *const null_uavs[8] = {nullptr};
    static ID3D11ShaderResourceView *const null_srvs[8] = {nullptr};

    static const UINT null_counts[8] = {
        0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
        0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
    };

    auto *d3d = static_cast<d3d11 *>(state->platform);

    if (!device_alive(d3d) || kernel == nullptr) {
        return false;
    }

    D3D11_MAPPED_SUBRESOURCE mapped;
    std::memset(&mapped, 0, sizeof(mapped));

    if (FAILED(d3d->context->Map(d3d->params, 0, D3D11_MAP_WRITE_DISCARD, 0,
                                 &mapped)) ||
        mapped.pData == nullptr) {
        return false;
    }

    std::memcpy(mapped.pData, params, sizeof(*params));
    d3d->context->Unmap(d3d->params, 0);
    d3d->context->CSSetConstantBuffers(0, 1, &d3d->params);

    for (std::size_t i = 0; i < count; ++i) {
        const auto *buffer =
            static_cast<const d3d11_buffer *>(refs[i].buffer->backend);

        if (refs[i].buffer->weight) {
            d3d->context->CSSetShaderResources(refs[i].slot, 1, &buffer->srv);
        } else {
            ID3D11UnorderedAccessView *uav = buffer->uav;

            d3d->context->CSSetUnorderedAccessViews(refs[i].slot, 1, &uav,
                                                    null_counts);
        }
    }

    d3d->context->CSSetShader(static_cast<ID3D11ComputeShader *>(kernel),
                              nullptr, 0);

    d3d->context->Dispatch(gx, gy, gz);

    d3d->context->CSSetUnorderedAccessViews(0, 8, null_uavs, null_counts);
    d3d->context->CSSetShaderResources(0, 8, null_srvs);
    d3d->context->CSSetShader(nullptr, nullptr, 0);

    return true;
}

bool device_lost(const backend_state *state) {
    return !device_alive(static_cast<const d3d11 *>(state->platform));
}

std::size_t adapter_total_bytes(const backend_state *state) {
    const auto *d3d = static_cast<const d3d11 *>(state->platform);
    return d3d->adapter_total;
}

void fingerprint(const backend_state *state, std::uint64_t *out_hash) {
    const auto *d3d = static_cast<const d3d11 *>(state->platform);

    *out_hash = hash(d3d->adapter_description,
                     std::strlen(d3d->adapter_description), *out_hash);

    *out_hash =
        hash(&d3d->adapter_vendor, sizeof(d3d->adapter_vendor), *out_hash);

    *out_hash =
        hash(&d3d->adapter_device, sizeof(d3d->adapter_device), *out_hash);

    *out_hash =
        hash(&d3d->adapter_revision, sizeof(d3d->adapter_revision), *out_hash);

    *out_hash =
        hash(&d3d->adapter_memory, sizeof(d3d->adapter_memory), *out_hash);
}

} // namespace

const backend backend_ops = {
    mano::inference::gpu::backend_create,
    mano::inference::gpu::backend_destroy,
    mano::inference::gpu::buffer_create,
    mano::inference::gpu::buffer_destroy,
    mano::inference::gpu::buffer_upload,
    mano::inference::gpu::buffer_download,
    mano::inference::gpu::kernel_compile,
    mano::inference::gpu::kernel_destroy,
    nullptr,
    nullptr,
    mano::inference::gpu::dispatch,
    mano::inference::gpu::device_lost,
    mano::inference::gpu::adapter_total_bytes,
    mano::inference::gpu::fingerprint,
    false,
};
} // namespace mano::inference::gpu
