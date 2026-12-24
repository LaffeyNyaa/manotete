#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>

#include "manotete/inference/gpu/backend.h"

#define INITGUID
#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>

#include "manotete/inference/gpu/dxgi_common.h"

namespace manotete::inference::gpu {
namespace {
struct d3d11_buffer {
    ID3D11Buffer *buffer;
    ID3D11UnorderedAccessView *uav;
    ID3D11ShaderResourceView *srv;
};

struct d3d11 {
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    ID3D11Buffer *params = nullptr;
    ID3D11Buffer *staging = nullptr;
    std::size_t staging_bytes = 0;
    std::size_t adapter_total = 0;
    std::array<char, 128> adapter_description{};
    UINT adapter_vendor = 0;
    UINT adapter_device = 0;
    UINT adapter_revision = 0;
    unsigned long long adapter_memory = 0;
};

constexpr std::array<D3D_FEATURE_LEVEL, 1> feature_levels = {
    D3D_FEATURE_LEVEL_11_1,
};

constexpr std::size_t staging_granularity = 1U << 16U;

struct d3d11_backend {
    template <typename element_type>
    static void release(element_type *&pointer) {
        if (pointer != nullptr) {
            pointer->Release();
            pointer = nullptr;
        }
    }

    static bool snapshot_adapter(d3d11 *d3d) {
        IDXGIDevice *device = nullptr;
        IDXGIAdapter *adapter = nullptr;
        IDXGIAdapter1 *adapter1 = nullptr;
        DXGI_ADAPTER_DESC1 desc;
        std::memset(&desc, 0, sizeof(desc));

        if (SUCCEEDED(d3d->device->QueryInterface(
                dxgi_adapter::iid(dxgi_interface::Device),
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                reinterpret_cast<void **>(&device))) &&
            SUCCEEDED(device->GetAdapter(&adapter)) &&
            SUCCEEDED(adapter->QueryInterface(
                dxgi_adapter::iid(dxgi_interface::Adapter1),
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                reinterpret_cast<void **>(&adapter1))) &&
            SUCCEEDED(adapter1->GetDesc1(&desc))) {
            d3d->adapter_total = desc.DedicatedVideoMemory;
            d3d->adapter_vendor = desc.VendorId;
            d3d->adapter_device = desc.DeviceId;
            d3d->adapter_revision = desc.Revision;
            d3d->adapter_memory = desc.DedicatedVideoMemory;

            WideCharToMultiByte(
                CP_UTF8, 0, std::span<WCHAR>{desc.Description}.data(), -1,
                d3d->adapter_description.data(),
                static_cast<int>(sizeof(d3d->adapter_description)), nullptr,
                nullptr);

            d3d->adapter_description.at(d3d->adapter_description.size() - 1) =
                '\0';
        }

        release(adapter1);
        release(adapter);
        release(device);

        return d3d->adapter_total != 0;
    }

    static bool create_context(d3d11 *d3d) {
        IDXGIAdapter1 *adapter = dxgi_adapter::best();
        auto granted = D3D_FEATURE_LEVEL_11_1;
        bool ok = false;

        if (adapter != nullptr &&
            SUCCEEDED(D3D11CreateDevice(
                adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                feature_levels.data(), static_cast<UINT>(feature_levels.size()),
                D3D11_SDK_VERSION, &d3d->device, &granted, &d3d->context)) &&
            granted >= D3D_FEATURE_LEVEL_11_1) {
            ok = true;
        }

        if (!ok) {
            release(d3d->context);
            release(d3d->device);
        }

        release(adapter);

        if (!ok &&
            SUCCEEDED(D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                feature_levels.data(), static_cast<UINT>(feature_levels.size()),
                D3D11_SDK_VERSION, &d3d->device, &granted, &d3d->context)) &&
            granted >= D3D_FEATURE_LEVEL_11_1) {
            ok = true;
        }

        if (!ok) {
            release(d3d->context);
            release(d3d->device);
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
            release(d3d->context);
            release(d3d->device);
            return false;
        }

        return true;
    }

    static bool backend_create(backend_state *state) {
        std::unique_ptr<d3d11> d3d;

        try {
            d3d = std::make_unique<d3d11>();
        } catch (const std::bad_alloc &) {
            return false;
        }

        if (!create_context(d3d.get())) {
            return false;
        }

        state->platform = d3d.release();
        return true;
    }

    static void backend_destroy(backend_state *state) {
        auto *d3d = static_cast<d3d11 *>(state->platform);

        if (d3d == nullptr) {
            return;
        }

        std::unique_ptr<d3d11> owned(d3d);

        release(owned->params);
        release(owned->staging);
        release(owned->context);
        release(owned->device);

        owned.reset();
        state->platform = nullptr;
    }

    static bool device_alive(const d3d11 *d3d) {
        return d3d != nullptr && d3d->device != nullptr &&
               d3d->context != nullptr &&
               SUCCEEDED(d3d->device->GetDeviceRemovedReason());
    }

    static bool make_uav(d3d11 *d3d, ID3D11Buffer *resource, UINT num_elements,
                         ID3D11UnorderedAccessView **out) {
        D3D11_UNORDERED_ACCESS_VIEW_DESC view;
        std::memset(&view, 0, sizeof(view));
        view.Format = DXGI_FORMAT_R32_TYPELESS;
        view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        // NOLINTBEGIN(cppcoreguidelines-pro-type-union-access) the D3D11
        // descriptor exposes the buffer members through a union selected by
        // ViewDimension
        view.Buffer.FirstElement = 0;
        view.Buffer.NumElements = num_elements;
        view.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
        // NOLINTEND(cppcoreguidelines-pro-type-union-access)

        return SUCCEEDED(
            d3d->device->CreateUnorderedAccessView(resource, &view, out));
    }

    static bool make_srv(d3d11 *d3d, ID3D11Buffer *resource, UINT num_elements,
                         ID3D11ShaderResourceView **out) {
        D3D11_SHADER_RESOURCE_VIEW_DESC view;
        std::memset(&view, 0, sizeof(view));
        view.Format = DXGI_FORMAT_R32_TYPELESS;
        view.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
        // NOLINTBEGIN(cppcoreguidelines-pro-type-union-access) the D3D11
        // descriptor exposes the buffer members through a union selected by
        // ViewDimension
        view.BufferEx.FirstElement = 0;
        view.BufferEx.NumElements = num_elements;
        view.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
        // NOLINTEND(cppcoreguidelines-pro-type-union-access)

        return SUCCEEDED(
            d3d->device->CreateShaderResourceView(resource, &view, out));
    }

    static bool buffer_create(backend_state *state, buffer *record) {
        auto *d3d = static_cast<d3d11 *>(state->platform);

        if (!device_alive(d3d)) {
            return false;
        }

        std::unique_ptr<d3d11_buffer> buffer;

        try {
            buffer = std::make_unique<d3d11_buffer>();
        } catch (const std::bad_alloc &) {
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
            SUCCEEDED(
                d3d->device->CreateBuffer(&desc, nullptr, &buffer->buffer)) &&
            (record->weight ? make_srv(d3d, buffer->buffer, desc.ByteWidth / 4,
                                       &buffer->srv)
                            : make_uav(d3d, buffer->buffer, desc.ByteWidth / 4,
                                       &buffer->uav));

        if (!ok) {
            release(buffer->buffer);
            return false;
        }

        record->backend = buffer.release();
        return true;
    }

    static void buffer_destroy(backend_state *state, buffer *record) {
        (void)state;
        auto *buffer = static_cast<d3d11_buffer *>(record->backend);

        if (buffer == nullptr) {
            return;
        }

        std::unique_ptr<d3d11_buffer> owned(buffer);

        release(owned->uav);
        release(owned->srv);
        release(owned->buffer);

        owned.reset();
        record->backend = nullptr;
    }

    static bool buffer_upload(backend_state *state, const buffer *record,
                              std::span<const std::byte> data,
                              std::size_t offset) {
        auto *d3d = static_cast<d3d11 *>(state->platform);
        const auto *buffer = static_cast<const d3d11_buffer *>(record->backend);

        if (!device_alive(d3d) || buffer == nullptr ||
            buffer->buffer == nullptr || data.empty()) {
            return false;
        }

        D3D11_BUFFER_DESC current;
        buffer->buffer->GetDesc(&current);

        if (offset > current.ByteWidth ||
            data.size() > current.ByteWidth - offset) {
            return false;
        }

        if (offset == 0 && data.size() == record->bytes) {
            d3d->context->UpdateSubresource(buffer->buffer, 0, nullptr,
                                            data.data(), 0, 0);

            return device_alive(d3d);
        }

        D3D11_BOX box;
        box.left = static_cast<UINT>(offset);
        box.right = static_cast<UINT>(offset + data.size());
        box.top = 0;
        box.bottom = 1;
        box.front = 0;
        box.back = 1;

        d3d->context->UpdateSubresource(buffer->buffer, 0, &box, data.data(), 0,
                                        0);

        return device_alive(d3d);
    }

    static bool ensure_staging(d3d11 *d3d, std::size_t bytes) {
        if (d3d->staging != nullptr && d3d->staging_bytes >= bytes) {
            return true;
        }

        if (d3d->staging != nullptr) {
            release(d3d->staging);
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

    static bool buffer_download(backend_state *state, const buffer *record,
                                std::span<std::byte> data, std::size_t offset) {
        auto *d3d = static_cast<d3d11 *>(state->platform);
        const auto *buffer = static_cast<const d3d11_buffer *>(record->backend);

        if (!device_alive(d3d) || buffer == nullptr ||
            buffer->buffer == nullptr || data.empty()) {
            return false;
        }

        D3D11_BUFFER_DESC current;
        buffer->buffer->GetDesc(&current);

        if (offset > current.ByteWidth ||
            data.size() > current.ByteWidth - offset) {
            return false;
        }

        if (!ensure_staging(d3d, data.size())) {
            return false;
        }

        D3D11_BOX copy_box;
        copy_box.left = static_cast<UINT>(offset);
        copy_box.right = static_cast<UINT>(offset + data.size());
        copy_box.top = 0;
        copy_box.bottom = 1;
        copy_box.front = 0;
        copy_box.back = 1;

        d3d->context->CopySubresourceRegion(d3d->staging, 0, 0, 0, 0,
                                            buffer->buffer, 0, &copy_box);

        d3d->context->Flush();

        D3D11_MAPPED_SUBRESOURCE mapped;
        std::memset(&mapped, 0, sizeof(mapped));

        if (FAILED(d3d->context->Map(d3d->staging, 0, D3D11_MAP_READ, 0,
                                     &mapped)) ||
            mapped.pData == nullptr) {
            return false;
        }

        std::memcpy(data.data(), mapped.pData, data.size());
        d3d->context->Unmap(d3d->staging, 0);

        return true;
    }

    static bool kernel_compile(backend_state *state, const void *code,
                               std::size_t size, void **out_kernel) {
        auto *d3d = static_cast<d3d11 *>(state->platform);

        if (!device_alive(d3d) || code == nullptr || out_kernel == nullptr) {
            return false;
        }

        ID3D11ComputeShader *shader = nullptr;

        if (FAILED(d3d->device->CreateComputeShader(code, size, nullptr,
                                                    &shader))) {
            return false;
        }

        *out_kernel = shader;
        return true;
    }

    static void kernel_destroy(backend_state *state, void *kernel) {
        (void)state;

        if (kernel == nullptr) {
            return;
        }

        static_cast<ID3D11ComputeShader *>(kernel)->Release();
    }

    static bool dispatch(backend_state *state, void *kernel, std::uint32_t gx,
                         std::uint32_t gy, std::uint32_t gz,
                         const param_block *params, const binding_ref *refs,
                         std::size_t count) {
        static constexpr std::array<ID3D11UnorderedAccessView *, 8> null_uavs =
            {
                nullptr, nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr, nullptr,
        };

        static constexpr std::array<ID3D11ShaderResourceView *, 8> null_srvs = {
            nullptr, nullptr, nullptr, nullptr,
            nullptr, nullptr, nullptr, nullptr,
        };

        static constexpr std::array<UINT, 8> null_counts = {
            0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU,
            0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU,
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

        const std::span<const binding_ref> bound{refs, count};

        for (const binding_ref &entry : bound) {
            const auto *buffer =
                static_cast<const d3d11_buffer *>(entry.buffer->backend);

            if (entry.buffer->weight) {
                d3d->context->CSSetShaderResources(entry.slot, 1, &buffer->srv);
            } else {
                ID3D11UnorderedAccessView *uav = buffer->uav;

                d3d->context->CSSetUnorderedAccessViews(entry.slot, 1, &uav,
                                                        null_counts.data());
            }
        }

        d3d->context->CSSetShader(static_cast<ID3D11ComputeShader *>(kernel),
                                  nullptr, 0);

        d3d->context->Dispatch(gx, gy, gz);

        d3d->context->CSSetUnorderedAccessViews(0, 8, null_uavs.data(),
                                                null_counts.data());

        d3d->context->CSSetShaderResources(0, 8, null_srvs.data());
        d3d->context->CSSetShader(nullptr, nullptr, 0);

        return true;
    }

    static bool device_lost(const backend_state *state) {
        return !device_alive(static_cast<const d3d11 *>(state->platform));
    }

    static std::size_t adapter_total_bytes(const backend_state *state) {
        const auto *d3d = static_cast<const d3d11 *>(state->platform);
        return d3d->adapter_total;
    }

    static void fingerprint(const backend_state *state,
                            std::uint64_t *out_hash) {
        const auto *d3d = static_cast<const d3d11 *>(state->platform);

        *out_hash = hash(hash_input{
            .data = d3d->adapter_description.data(),
            .size = std::strlen(d3d->adapter_description.data()),
            .seed = *out_hash,
        });

        *out_hash = hash(hash_input{
            .data = &d3d->adapter_vendor,
            .size = sizeof(d3d->adapter_vendor),
            .seed = *out_hash,
        });

        *out_hash = hash(hash_input{
            .data = &d3d->adapter_device,
            .size = sizeof(d3d->adapter_device),
            .seed = *out_hash,
        });

        *out_hash = hash(hash_input{
            .data = &d3d->adapter_revision,
            .size = sizeof(d3d->adapter_revision),
            .seed = *out_hash,
        });

        *out_hash = hash(hash_input{
            .data = &d3d->adapter_memory,
            .size = sizeof(d3d->adapter_memory),
            .seed = *out_hash,
        });
    }
};
} // namespace

constexpr backend backend_ops = {
    .create = &d3d11_backend::backend_create,
    .destroy = &d3d11_backend::backend_destroy,
    .buffer_create = &d3d11_backend::buffer_create,
    .buffer_destroy = &d3d11_backend::buffer_destroy,
    .buffer_upload = &d3d11_backend::buffer_upload,
    .buffer_download = &d3d11_backend::buffer_download,
    .kernel_compile = &d3d11_backend::kernel_compile,
    .kernel_destroy = &d3d11_backend::kernel_destroy,
    .kernel_binary_export = nullptr,
    .kernel_binary_import = nullptr,
    .dispatch = &d3d11_backend::dispatch,
    .device_lost = &d3d11_backend::device_lost,
    .adapter_total_bytes = &d3d11_backend::adapter_total_bytes,
    .fingerprint = &d3d11_backend::fingerprint,
    .supports_slot_alias = false,
};
} // namespace manotete::inference::gpu
