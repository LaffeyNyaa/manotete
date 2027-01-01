#include "manotete/inference/gpu/d3d11_backend.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NOMINMAX
#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>

#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/dxgi_common.h"

#define MANO_INFER_D3D11_RELEASE(ptr)                                          \
    do {                                                                       \
        if ((ptr) != NULL) {                                                   \
            (void)(ptr)->lpVtbl->Release(ptr);                                 \
            (ptr) = NULL;                                                      \
        }                                                                      \
    } while (0)

#define MANO_INFER_D3D11_STAGING_GRANULARITY (1U << 16U)

typedef struct {
    ID3D11Buffer *buffer;
    ID3D11UnorderedAccessView *uav;
    ID3D11ShaderResourceView *srv;
} mano_infer_d3d11_buffer_t;

struct mano_infer_d3d11_backend {
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    ID3D11Buffer *params;
    ID3D11Buffer *staging;
    size_t staging_bytes;
    size_t adapter_total;
    char adapter_description[128];
    UINT adapter_vendor;
    UINT adapter_device;
    UINT adapter_revision;
    unsigned long long adapter_memory;
};

static bool d3d11_device_alive(const struct mano_infer_d3d11_backend *d3d) {
    return d3d != NULL && d3d->device != NULL && d3d->context != NULL &&
           SUCCEEDED(d3d->device->lpVtbl->GetDeviceRemovedReason(d3d->device));
}

static bool d3d11_snapshot_adapter(struct mano_infer_d3d11_backend *d3d) {
    IDXGIDevice *device = NULL;
    IDXGIAdapter *adapter = NULL;
    IDXGIAdapter1 *adapter1 = NULL;
    DXGI_ADAPTER_DESC1 desc;
    memset(&desc, 0, sizeof(desc));

    if (SUCCEEDED(d3d->device->lpVtbl->QueryInterface(
            d3d->device, mano_infer_dxgi_iid(MANO_INFER_DXGI_DEVICE),
            (void **)&device)) &&
        SUCCEEDED(device->lpVtbl->GetAdapter(device, &adapter)) &&
        SUCCEEDED(adapter->lpVtbl->QueryInterface(
            adapter, mano_infer_dxgi_iid(MANO_INFER_DXGI_ADAPTER1),
            (void **)&adapter1)) &&
        SUCCEEDED(adapter1->lpVtbl->GetDesc1(adapter1, &desc))) {
        d3d->adapter_total = (size_t)desc.DedicatedVideoMemory;
        d3d->adapter_vendor = desc.VendorId;
        d3d->adapter_device = desc.DeviceId;
        d3d->adapter_revision = desc.Revision;
        d3d->adapter_memory = (unsigned long long)desc.DedicatedVideoMemory;

        (void)WideCharToMultiByte(
            CP_UTF8, 0U, desc.Description, -1, d3d->adapter_description,
            (int)sizeof(d3d->adapter_description), NULL, NULL);

        d3d->adapter_description[sizeof(d3d->adapter_description) - 1U] = '\0';
    }

    MANO_INFER_D3D11_RELEASE(adapter1);
    MANO_INFER_D3D11_RELEASE(adapter);
    MANO_INFER_D3D11_RELEASE(device);
    return d3d->adapter_total != 0U;
}

static mano_status_t
d3d11_create_context(struct mano_infer_d3d11_backend *d3d) {
    static const D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_1};
    const UINT count = (UINT)(sizeof(requested) / sizeof(requested[0]));
    D3D_FEATURE_LEVEL granted = D3D_FEATURE_LEVEL_9_1;
    IDXGIAdapter1 *adapter = mano_infer_dxgi_best_adapter();
    bool ok = false;

    if (adapter != NULL &&
        SUCCEEDED(D3D11CreateDevice((IDXGIAdapter *)adapter,
                                    D3D_DRIVER_TYPE_UNKNOWN, NULL, 0U,
                                    requested, count, D3D11_SDK_VERSION,
                                    &d3d->device, &granted, &d3d->context)) &&
        granted >= D3D_FEATURE_LEVEL_11_1) {
        ok = true;
    }

    if (!ok) {
        MANO_INFER_D3D11_RELEASE(d3d->context);
        MANO_INFER_D3D11_RELEASE(d3d->device);
    }

    MANO_INFER_D3D11_RELEASE(adapter);

    if (!ok &&
        SUCCEEDED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0U,
                                    requested, count, D3D11_SDK_VERSION,
                                    &d3d->device, &granted, &d3d->context)) &&
        granted >= D3D_FEATURE_LEVEL_11_1) {
        ok = true;
    }

    if (!ok) {
        MANO_INFER_D3D11_RELEASE(d3d->context);
        MANO_INFER_D3D11_RELEASE(d3d->device);
    }

    if (d3d->device == NULL || d3d->context == NULL) {
        return MANO_ERR_STATE;
    }

    (void)d3d11_snapshot_adapter(d3d);

    D3D11_BUFFER_DESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.ByteWidth = 64U;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(d3d->device->lpVtbl->CreateBuffer(d3d->device, &desc, NULL,
                                                 &d3d->params))) {
        MANO_INFER_D3D11_RELEASE(d3d->context);
        MANO_INFER_D3D11_RELEASE(d3d->device);
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

static mano_status_t d3d11_make_uav(struct mano_infer_d3d11_backend *d3d,
                                    ID3D11Buffer *resource, UINT num_elements,
                                    ID3D11UnorderedAccessView **out) {
    D3D11_UNORDERED_ACCESS_VIEW_DESC view;
    memset(&view, 0, sizeof(view));
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    view.Buffer.FirstElement = 0U;
    view.Buffer.NumElements = num_elements;
    view.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;

    return SUCCEEDED(d3d->device->lpVtbl->CreateUnorderedAccessView(
               d3d->device, (ID3D11Resource *)resource, &view, out))
               ? MANO_OK
               : MANO_ERR_STATE;
}

static mano_status_t d3d11_make_srv(struct mano_infer_d3d11_backend *d3d,
                                    ID3D11Buffer *resource, UINT num_elements,
                                    ID3D11ShaderResourceView **out) {
    D3D11_SHADER_RESOURCE_VIEW_DESC view;
    memset(&view, 0, sizeof(view));
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    view.BufferEx.FirstElement = 0U;
    view.BufferEx.NumElements = num_elements;
    view.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;

    return SUCCEEDED(d3d->device->lpVtbl->CreateShaderResourceView(
               d3d->device, (ID3D11Resource *)resource, &view, out))
               ? MANO_OK
               : MANO_ERR_STATE;
}

static mano_status_t d3d11_ensure_staging(struct mano_infer_d3d11_backend *d3d,
                                          size_t bytes) {
    if (d3d->staging != NULL && d3d->staging_bytes >= bytes) {
        return MANO_OK;
    }

    MANO_INFER_D3D11_RELEASE(d3d->staging);
    d3d->staging_bytes = 0U;

    const size_t rounded = (bytes + MANO_INFER_D3D11_STAGING_GRANULARITY - 1U) &
                           ~(MANO_INFER_D3D11_STAGING_GRANULARITY - 1U);

    D3D11_BUFFER_DESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.ByteWidth = (UINT)rounded;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    if (FAILED(d3d->device->lpVtbl->CreateBuffer(d3d->device, &desc, NULL,
                                                 &d3d->staging))) {
        return MANO_ERR_STATE;
    }

    d3d->staging_bytes = rounded;
    return MANO_OK;
}

mano_status_t
mano_infer_d3d11_backend_create(mano_infer_backend_state_t *state) {
    if (state == NULL) {
        return MANO_ERR_INVALID;
    }

    struct mano_infer_d3d11_backend *d3d = calloc(1U, sizeof(*d3d));

    if (d3d == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status = d3d11_create_context(d3d);

    if (status != MANO_OK) {
        free(d3d);
        return status;
    }

    state->platform = d3d;
    return MANO_OK;
}

void mano_infer_d3d11_backend_destroy(mano_infer_backend_state_t *state) {
    if (state == NULL) {
        return;
    }

    struct mano_infer_d3d11_backend *d3d = state->platform;

    if (d3d == NULL) {
        return;
    }

    MANO_INFER_D3D11_RELEASE(d3d->params);
    MANO_INFER_D3D11_RELEASE(d3d->staging);
    MANO_INFER_D3D11_RELEASE(d3d->context);
    MANO_INFER_D3D11_RELEASE(d3d->device);
    free(d3d);
    state->platform = NULL;
}

mano_status_t
mano_infer_d3d11_backend_buffer_create(mano_infer_backend_state_t *state,
                                       mano_infer_buffer_t *record) {
    if (state == NULL || record == NULL) {
        return MANO_ERR_INVALID;
    }

    struct mano_infer_d3d11_backend *d3d = state->platform;

    if (!d3d11_device_alive(d3d)) {
        return MANO_ERR_STATE;
    }

    mano_infer_d3d11_buffer_t *buffer = calloc(1U, sizeof(*buffer));

    if (buffer == NULL) {
        return MANO_ERR_ALLOC;
    }

    D3D11_BUFFER_DESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.ByteWidth = (UINT)record->bytes;
    desc.Usage = D3D11_USAGE_DEFAULT;

    desc.BindFlags = record->weight ? D3D11_BIND_SHADER_RESOURCE
                                    : D3D11_BIND_UNORDERED_ACCESS;

    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;

    mano_status_t status = MANO_ERR_STATE;

    if (SUCCEEDED(d3d->device->lpVtbl->CreateBuffer(d3d->device, &desc, NULL,
                                                    &buffer->buffer))) {
        status = record->weight
                     ? d3d11_make_srv(d3d, buffer->buffer, desc.ByteWidth / 4U,
                                      &buffer->srv)
                     : d3d11_make_uav(d3d, buffer->buffer, desc.ByteWidth / 4U,
                                      &buffer->uav);
    }

    if (status != MANO_OK) {
        MANO_INFER_D3D11_RELEASE(buffer->uav);
        MANO_INFER_D3D11_RELEASE(buffer->srv);
        MANO_INFER_D3D11_RELEASE(buffer->buffer);
        free(buffer);
        return status;
    }

    record->backend = buffer;
    return MANO_OK;
}

void mano_infer_d3d11_backend_buffer_destroy(mano_infer_backend_state_t *state,
                                             mano_infer_buffer_t *record) {
    (void)state;

    if (record == NULL) {
        return;
    }

    mano_infer_d3d11_buffer_t *buffer = record->backend;

    if (buffer == NULL) {
        return;
    }

    MANO_INFER_D3D11_RELEASE(buffer->uav);
    MANO_INFER_D3D11_RELEASE(buffer->srv);
    MANO_INFER_D3D11_RELEASE(buffer->buffer);
    free(buffer);
    record->backend = NULL;
}

mano_status_t mano_infer_d3d11_backend_buffer_upload(
    mano_infer_backend_state_t *state, const mano_infer_buffer_t *record,
    const uint8_t *data, size_t size, size_t offset) {
    if (state == NULL || record == NULL || data == NULL || size == 0U) {
        return MANO_ERR_INVALID;
    }

    struct mano_infer_d3d11_backend *d3d = state->platform;
    const mano_infer_d3d11_buffer_t *buffer = record->backend;

    if (!d3d11_device_alive(d3d)) {
        return MANO_ERR_STATE;
    }

    if (buffer == NULL || buffer->buffer == NULL) {
        return MANO_ERR_INVALID;
    }

    D3D11_BUFFER_DESC current;
    buffer->buffer->lpVtbl->GetDesc(buffer->buffer, &current);

    if (offset > current.ByteWidth || size > current.ByteWidth - offset) {
        return MANO_ERR_RANGE;
    }

    if (offset == 0U && size == record->bytes) {
        d3d->context->lpVtbl->UpdateSubresource(
            d3d->context, (ID3D11Resource *)buffer->buffer, 0U, NULL, data, 0U,
            0U);

        return d3d11_device_alive(d3d) ? MANO_OK : MANO_ERR_STATE;
    }

    D3D11_BOX box;
    box.left = (UINT)offset;
    box.right = (UINT)(offset + size);
    box.top = 0U;
    box.bottom = 1U;
    box.front = 0U;
    box.back = 1U;

    d3d->context->lpVtbl->UpdateSubresource(
        d3d->context, (ID3D11Resource *)buffer->buffer, 0U, &box, data, 0U, 0U);

    return d3d11_device_alive(d3d) ? MANO_OK : MANO_ERR_STATE;
}

mano_status_t mano_infer_d3d11_backend_buffer_download(
    mano_infer_backend_state_t *state, const mano_infer_buffer_t *record,
    uint8_t *data, size_t size, size_t offset) {
    if (state == NULL || record == NULL || data == NULL || size == 0U) {
        return MANO_ERR_INVALID;
    }

    struct mano_infer_d3d11_backend *d3d = state->platform;
    const mano_infer_d3d11_buffer_t *buffer = record->backend;

    if (!d3d11_device_alive(d3d)) {
        return MANO_ERR_STATE;
    }

    if (buffer == NULL || buffer->buffer == NULL) {
        return MANO_ERR_INVALID;
    }

    D3D11_BUFFER_DESC current;
    buffer->buffer->lpVtbl->GetDesc(buffer->buffer, &current);

    if (offset > current.ByteWidth || size > current.ByteWidth - offset) {
        return MANO_ERR_RANGE;
    }

    if (d3d11_ensure_staging(d3d, size) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    D3D11_BOX copy_box;
    copy_box.left = (UINT)offset;
    copy_box.right = (UINT)(offset + size);
    copy_box.top = 0U;
    copy_box.bottom = 1U;
    copy_box.front = 0U;
    copy_box.back = 1U;

    d3d->context->lpVtbl->CopySubresourceRegion(
        d3d->context, (ID3D11Resource *)d3d->staging, 0U, 0U, 0U, 0U,
        (ID3D11Resource *)buffer->buffer, 0U, &copy_box);

    d3d->context->lpVtbl->Flush(d3d->context);

    D3D11_MAPPED_SUBRESOURCE mapped;
    memset(&mapped, 0, sizeof(mapped));

    if (FAILED(d3d->context->lpVtbl->Map(d3d->context,
                                         (ID3D11Resource *)d3d->staging, 0U,
                                         D3D11_MAP_READ, 0U, &mapped)) ||
        mapped.pData == NULL) {
        return MANO_ERR_STATE;
    }

    memcpy(data, mapped.pData, size);

    d3d->context->lpVtbl->Unmap(d3d->context, (ID3D11Resource *)d3d->staging,
                                0U);

    return MANO_OK;
}

mano_status_t
mano_infer_d3d11_backend_kernel_compile(mano_infer_backend_state_t *state,
                                        const void *code, size_t size,
                                        void **out_kernel) {
    if (state == NULL || code == NULL || out_kernel == NULL) {
        return MANO_ERR_INVALID;
    }

    struct mano_infer_d3d11_backend *d3d = state->platform;

    if (!d3d11_device_alive(d3d)) {
        return MANO_ERR_STATE;
    }

    ID3D11ComputeShader *shader = NULL;

    if (FAILED(d3d->device->lpVtbl->CreateComputeShader(d3d->device, code, size,
                                                        NULL, &shader))) {
        return MANO_ERR_STATE;
    }

    *out_kernel = shader;
    return MANO_OK;
}

void mano_infer_d3d11_backend_kernel_destroy(mano_infer_backend_state_t *state,
                                             void *kernel) {
    (void)state;

    if (kernel == NULL) {
        return;
    }

    ID3D11ComputeShader *shader = kernel;
    (void)shader->lpVtbl->Release(shader);
}

mano_status_t mano_infer_d3d11_backend_dispatch(
    mano_infer_backend_state_t *state, void *kernel, uint32_t gx, uint32_t gy,
    uint32_t gz, const mano_param_block_t *params,
    const mano_infer_binding_ref_t *bindings, size_t binding_count) {
    ID3D11UnorderedAccessView *null_uavs[8] = {0};
    ID3D11ShaderResourceView *null_srvs[8] = {0};

    const UINT null_counts[8] = {0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU,
                                 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU,
                                 0xFFFFFFFFU, 0xFFFFFFFFU};

    if (state == NULL || kernel == NULL || params == NULL) {
        return MANO_ERR_INVALID;
    }

    struct mano_infer_d3d11_backend *d3d = state->platform;

    if (!d3d11_device_alive(d3d)) {
        return MANO_ERR_STATE;
    }

    D3D11_MAPPED_SUBRESOURCE mapped;
    memset(&mapped, 0, sizeof(mapped));

    if (FAILED(d3d->context->lpVtbl->Map(
            d3d->context, (ID3D11Resource *)d3d->params, 0U,
            D3D11_MAP_WRITE_DISCARD, 0U, &mapped)) ||
        mapped.pData == NULL) {
        return MANO_ERR_STATE;
    }

    memcpy(mapped.pData, params, sizeof(*params));

    d3d->context->lpVtbl->Unmap(d3d->context, (ID3D11Resource *)d3d->params,
                                0U);

    d3d->context->lpVtbl->CSSetConstantBuffers(d3d->context, 0U, 1U,
                                               &d3d->params);

    for (size_t i = 0U; i < binding_count; ++i) {
        const mano_infer_d3d11_buffer_t *buffer = bindings[i].buffer->backend;

        if (bindings[i].buffer->weight) {
            d3d->context->lpVtbl->CSSetShaderResources(
                d3d->context, bindings[i].slot, 1U, &buffer->srv);
        } else {
            ID3D11UnorderedAccessView *uav = buffer->uav;

            d3d->context->lpVtbl->CSSetUnorderedAccessViews(
                d3d->context, bindings[i].slot, 1U, &uav, null_counts);
        }
    }

    d3d->context->lpVtbl->CSSetShader(d3d->context,
                                      (ID3D11ComputeShader *)kernel, NULL, 0U);

    d3d->context->lpVtbl->Dispatch(d3d->context, gx, gy, gz);

    d3d->context->lpVtbl->CSSetUnorderedAccessViews(d3d->context, 0U, 8U,
                                                    null_uavs, null_counts);

    d3d->context->lpVtbl->CSSetShaderResources(d3d->context, 0U, 8U, null_srvs);
    d3d->context->lpVtbl->CSSetShader(d3d->context, NULL, NULL, 0U);
    return MANO_OK;
}

bool mano_infer_d3d11_backend_device_lost(
    const mano_infer_backend_state_t *state) {
    if (state == NULL) {
        return true;
    }

    return !d3d11_device_alive(state->platform);
}

size_t mano_infer_d3d11_backend_adapter_total_bytes(
    const mano_infer_backend_state_t *state) {
    if (state == NULL || state->platform == NULL) {
        return 0U;
    }

    const struct mano_infer_d3d11_backend *d3d = state->platform;
    return d3d->adapter_total;
}

void mano_infer_d3d11_backend_fingerprint(
    const mano_infer_backend_state_t *state, uint64_t *out_hash) {
    if (state == NULL || state->platform == NULL || out_hash == NULL) {
        return;
    }

    const struct mano_infer_d3d11_backend *d3d = state->platform;

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        d3d->adapter_description, strlen(d3d->adapter_description), *out_hash});

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        &d3d->adapter_vendor, sizeof(d3d->adapter_vendor), *out_hash});

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        &d3d->adapter_device, sizeof(d3d->adapter_device), *out_hash});

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        &d3d->adapter_revision, sizeof(d3d->adapter_revision), *out_hash});

    *out_hash = mano_infer_gpu_hash((mano_infer_hash_input_t){
        &d3d->adapter_memory, sizeof(d3d->adapter_memory), *out_hash});
}
