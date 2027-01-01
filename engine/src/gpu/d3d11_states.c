#include "manotete/engine/gpu/d3d11_states.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <windows.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/backend_types.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/gpu/d3d11_states_shaders.h"
#include "manotete/engine/gpu/renderer_types.h"

#include "locales_embedded.h"
#include "shaders_embedded.h"

#define D3D11_STATES_SAMPLER_COUNT 3U

#define D3D11_STATES_FRAGMENT_FLOAT_COUNT 28U

static DXGI_FORMAT dxgi_format(mano_texture_format_t format) {
    return format == MANO_TEXTURE_FORMAT_R8 ? DXGI_FORMAT_R8_UNORM
                                            : DXGI_FORMAT_R8G8B8A8_UNORM;
}

static UINT texel_bytes(mano_texture_format_t format) {
    return format == MANO_TEXTURE_FORMAT_R8 ? 1U : 4U;
}

struct mano_d3d11_states {
    ID3D11Device *device;
    ID3D11DeviceContext *context;

    ID3D11Buffer *vertex_buffer;
    size_t vertex_capacity;
    ID3D11Buffer *index_buffer;
    size_t index_capacity;

    ID3D11Buffer *vertex_uniforms;
    ID3D11Buffer *fragment_uniforms;

    ID3D11VertexShader *vertex_shader;
    ID3D11PixelShader *pixel_shader;
    ID3D11InputLayout *input_layout;
    ID3D11BlendState *blend;
    ID3D11DepthStencilState *depth_state_off;
    ID3D11RasterizerState *rasterizer;
    ID3D11SamplerState *sampler;

    mano_pipeline_t current_pipeline;

    float clip_rect[4];
    bool clip_set;
    bool text_mode;

    float crossfade_values[MANO_CROSSFADE_PARAM_COUNT];

    bool crossfade_on;
};

static void log_error_key(const char *key) {
    mano_log_message(MANO_LOG_LEVEL_ERROR, key);
}

static void log_two(const char *key, unsigned int first, unsigned int second) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR, key, first, second);
}

static void log_one(const char *key, unsigned int value) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR, key, value);
}

static void bind_all_samplers(const mano_d3d11_states_t *states) {
    ID3D11SamplerState *const samplers[D3D11_STATES_SAMPLER_COUNT] = {
        states->sampler, states->sampler, states->sampler};

    states->context->lpVtbl->PSSetSamplers(
        states->context, 0U, D3D11_STATES_SAMPLER_COUNT, samplers);
}

static void update_uniforms(const mano_d3d11_states_t *states,
                            ID3D11Buffer *buffer, const float *values) {
    states->context->lpVtbl->UpdateSubresource(
        states->context, (ID3D11Resource *)buffer, 0U, NULL, values, 0U, 0U);
}

static void upload_fragment_uniforms(mano_d3d11_states_t *states) {
    float values[D3D11_STATES_FRAGMENT_FLOAT_COUNT];

    memset(values, 0, sizeof(values));

    values[0] = states->clip_rect[0];
    values[1] = states->clip_rect[1];
    values[2] = states->clip_rect[2];
    values[3] = states->clip_rect[3];
    values[4] = states->text_mode ? 1.0F : 0.0F;

    // The block's tail is the blend exactly as its caller composed it, flag
    // and weight included, so turning the path off is one cleared array.
    memcpy(&values[8], states->crossfade_values,
           sizeof(states->crossfade_values));

    update_uniforms(states, states->fragment_uniforms, values);
}

static ID3D11DepthStencilState *
create_depth_state(const mano_d3d11_states_t *states) {
    D3D11_DEPTH_STENCIL_DESC description;
    memset(&description, 0, sizeof(description));

    description.DepthEnable = FALSE;
    description.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    description.DepthFunc = D3D11_COMPARISON_ALWAYS;
    description.StencilEnable = FALSE;
    description.StencilReadMask = 0U;
    description.StencilWriteMask = 0U;
    description.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
    description.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    description.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    description.FrontFace.StencilFunc = D3D11_COMPARISON_NEVER;
    description.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
    description.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    description.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    description.BackFace.StencilFunc = D3D11_COMPARISON_NEVER;

    ID3D11DepthStencilState *created = NULL;

    if (FAILED(states->device->lpVtbl->CreateDepthStencilState(
            states->device, &description, &created))) {
        log_error_key(mano_i18n_embedded_key_logD3dDepthStencilStateFailed);
        return NULL;
    }

    return created;
}

static bool ensure_buffer(const mano_d3d11_states_t *states,
                          ID3D11Buffer **buffer, size_t *capacity, size_t bytes,
                          D3D11_BIND_FLAG bind_flags) {
    if (*buffer != NULL && bytes <= *capacity) {
        return true;
    }

    MANO_D3D11_RELEASE(*buffer);

    D3D11_BUFFER_DESC description;
    memset(&description, 0, sizeof(description));
    description.ByteWidth = (UINT)bytes;
    description.Usage = D3D11_USAGE_DYNAMIC;
    description.BindFlags = (UINT)bind_flags;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(states->device->lpVtbl->CreateBuffer(
            states->device, &description, NULL, buffer))) {
        *capacity = 0U;
        return false;
    }

    *capacity = bytes;
    return true;
}

static bool create_blend_state(mano_d3d11_states_t *states) {
    D3D11_BLEND_DESC description;
    memset(&description, 0, sizeof(description));
    description.AlphaToCoverageEnable = FALSE;
    description.IndependentBlendEnable = FALSE;

    for (UINT index = 0U; index < 8U; ++index) {
        D3D11_RENDER_TARGET_BLEND_DESC *target =
            &description.RenderTarget[index];

        target->BlendEnable = TRUE;
        target->SrcBlend = D3D11_BLEND_ONE;
        target->DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        target->BlendOp = D3D11_BLEND_OP_ADD;
        target->SrcBlendAlpha = D3D11_BLEND_ONE;
        target->DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        target->BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target->RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    }

    if (FAILED(states->device->lpVtbl->CreateBlendState(
            states->device, &description, &states->blend))) {
        log_error_key(mano_i18n_embedded_key_logD3dBlendStateFailed);
        return false;
    }

    return true;
}

static bool create_rasterizer(mano_d3d11_states_t *states) {
    D3D11_RASTERIZER_DESC description;
    memset(&description, 0, sizeof(description));
    description.FillMode = D3D11_FILL_SOLID;
    description.CullMode = D3D11_CULL_NONE;
    description.FrontCounterClockwise = FALSE;
    description.DepthBias = 0;
    description.DepthBiasClamp = 0.0F;
    description.SlopeScaledDepthBias = 0.0F;
    description.DepthClipEnable = TRUE;
    description.ScissorEnable = FALSE;
    description.MultisampleEnable = FALSE;
    description.AntialiasedLineEnable = FALSE;

    if (FAILED(states->device->lpVtbl->CreateRasterizerState(
            states->device, &description, &states->rasterizer))) {
        log_error_key(mano_i18n_embedded_key_logD3dRasterizerStateFailed);
        return false;
    }

    return true;
}

static bool create_sampler(mano_d3d11_states_t *states) {
    D3D11_SAMPLER_DESC description;
    memset(&description, 0, sizeof(description));
    description.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    description.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    description.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    description.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    description.MipLODBias = 0.0F;
    description.MaxAnisotropy = 0U;
    description.ComparisonFunc = D3D11_COMPARISON_NEVER;
    description.BorderColor[0] = 0.0F;
    description.BorderColor[1] = 0.0F;
    description.BorderColor[2] = 0.0F;
    description.BorderColor[3] = 0.0F;
    description.MinLOD = 0.0F;
    description.MaxLOD = D3D11_FLOAT32_MAX;

    if (FAILED(states->device->lpVtbl->CreateSamplerState(
            states->device, &description, &states->sampler))) {
        log_error_key(mano_i18n_embedded_key_logD3dSamplerStateFailed);
        return false;
    }

    return true;
}

static bool create_input_layout(mano_d3d11_states_t *states) {
    const HRESULT result = states->device->lpVtbl->CreateInputLayout(
        states->device, MANO_D3D11_INPUT_ELEMENTS, 6U,
        mano_engine_shaders_ui_vert_cso,
        (SIZE_T)mano_engine_shaders_ui_vert_cso_size, &states->input_layout);

    if (FAILED(result)) {
        log_one(mano_i18n_embedded_key_logD3dInputLayoutFailed,
                (unsigned int)result);

        return false;
    }

    states->context->lpVtbl->IASetInputLayout(states->context,
                                              states->input_layout);

    return true;
}

static bool create_shaders(mano_d3d11_states_t *states) {
    const HRESULT vertex_result = states->device->lpVtbl->CreateVertexShader(
        states->device, mano_engine_shaders_ui_vert_cso,
        (SIZE_T)mano_engine_shaders_ui_vert_cso_size, NULL,
        &states->vertex_shader);

    const HRESULT pixel_result = states->device->lpVtbl->CreatePixelShader(
        states->device, mano_engine_shaders_ui_cso,
        (SIZE_T)mano_engine_shaders_ui_cso_size, NULL, &states->pixel_shader);

    if (FAILED(vertex_result) || FAILED(pixel_result)) {
        log_two(mano_i18n_embedded_key_logD3dShadersFailed,
                (unsigned int)vertex_result, (unsigned int)pixel_result);

        return false;
    }

    return true;
}

static bool create_uniform_buffers(mano_d3d11_states_t *states) {
    D3D11_BUFFER_DESC uniforms;
    memset(&uniforms, 0, sizeof(uniforms));
    uniforms.Usage = D3D11_USAGE_DEFAULT;
    uniforms.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    uniforms.ByteWidth = 16U;

    if (FAILED(states->device->lpVtbl->CreateBuffer(
            states->device, &uniforms, NULL, &states->vertex_uniforms))) {
        log_error_key(mano_i18n_embedded_key_logUniformBuffersFailed);
        return false;
    }

    // Seven vec4s: the clip rectangle, the text parameters and the five the
    // cross-fade path reads.
    uniforms.ByteWidth =
        (UINT)(sizeof(float) * D3D11_STATES_FRAGMENT_FLOAT_COUNT);

    if (FAILED(states->device->lpVtbl->CreateBuffer(
            states->device, &uniforms, NULL, &states->fragment_uniforms))) {
        log_error_key(mano_i18n_embedded_key_logUniformBuffersFailed);
        return false;
    }

    states->context->lpVtbl->VSSetConstantBuffers(states->context, 0U, 1U,
                                                  &states->vertex_uniforms);

    return true;
}

mano_d3d11_states_t *mano_d3d11_states_create(void) {
    return calloc(1U, sizeof(mano_d3d11_states_t));
}

void mano_d3d11_states_destroy(mano_d3d11_states_t *states) {
    if (states == NULL) {
        return;
    }

    mano_d3d11_states_shutdown(states);
    free(states);
}

mano_status_t mano_d3d11_states_initialize(mano_d3d11_states_t *states,
                                           ID3D11Device *device,
                                           ID3D11DeviceContext *context) {
    if (states == NULL || device == NULL || context == NULL) {
        return MANO_ERR_INVALID;
    }

    states->device = device;
    states->context = context;

    if (!create_blend_state(states)) {
        return MANO_ERR_STATE;
    }

    states->depth_state_off = create_depth_state(states);

    if (states->depth_state_off == NULL) {
        return MANO_ERR_STATE;
    }

    if (!create_rasterizer(states) || !create_sampler(states) ||
        !create_input_layout(states) || !create_shaders(states) ||
        !create_uniform_buffers(states)) {
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

void mano_d3d11_states_apply_frame(mano_d3d11_states_t *states,
                                   ID3D11RenderTargetView *target,
                                   ID3D11DepthStencilView *depth_stencil_view,
                                   mano_pixel_size_t surface) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    const D3D11_VIEWPORT viewport = {
        .TopLeftX = 0.0F,
        .TopLeftY = 0.0F,
        .Width = (float)surface.width,
        .Height = (float)surface.height,
        .MinDepth = 0.0F,
        .MaxDepth = 1.0F,
    };

    ID3D11DeviceContext *context = states->context;

    context->lpVtbl->RSSetViewports(context, 1U, &viewport);
    context->lpVtbl->RSSetState(context, states->rasterizer);

    context->lpVtbl->OMSetRenderTargets(context, 1U, &target,
                                        depth_stencil_view);

    context->lpVtbl->OMSetBlendState(context, states->blend, NULL, 0xFFFFFFFFU);

    context->lpVtbl->OMSetDepthStencilState(context, states->depth_state_off,
                                            0U);

    bind_all_samplers(states);

    context->lpVtbl->IASetPrimitiveTopology(
        context, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // The frame clear resets the scissor to the full frame, so the first clip
    // of this frame must reach the context again even when it repeats.
    states->clip_set = false;
}

mano_status_t mano_d3d11_states_upload_stream(mano_d3d11_states_t *states,
                                              const void *vertices,
                                              size_t vertex_bytes,
                                              const void *indices,
                                              size_t index_bytes) {
    if (states == NULL || states->context == NULL || vertices == NULL ||
        indices == NULL) {
        return MANO_ERR_INVALID;
    }

    if (!ensure_buffer(states, &states->vertex_buffer, &states->vertex_capacity,
                       vertex_bytes, D3D11_BIND_VERTEX_BUFFER) ||
        !ensure_buffer(states, &states->index_buffer, &states->index_capacity,
                       index_bytes, D3D11_BIND_INDEX_BUFFER)) {
        return MANO_ERR_STATE;
    }

    ID3D11DeviceContext *context = states->context;
    D3D11_MAPPED_SUBRESOURCE mapped;
    memset(&mapped, 0, sizeof(mapped));

    if (FAILED(context->lpVtbl->Map(context,
                                    (ID3D11Resource *)states->vertex_buffer, 0U,
                                    D3D11_MAP_WRITE_DISCARD, 0U, &mapped))) {
        return MANO_ERR_STATE;
    }

    memcpy(mapped.pData, vertices, vertex_bytes);

    context->lpVtbl->Unmap(context, (ID3D11Resource *)states->vertex_buffer,
                           0U);

    memset(&mapped, 0, sizeof(mapped));

    if (FAILED(context->lpVtbl->Map(context,
                                    (ID3D11Resource *)states->index_buffer, 0U,
                                    D3D11_MAP_WRITE_DISCARD, 0U, &mapped))) {
        return MANO_ERR_STATE;
    }

    memcpy(mapped.pData, indices, index_bytes);
    context->lpVtbl->Unmap(context, (ID3D11Resource *)states->index_buffer, 0U);

    const UINT stride = (UINT)sizeof(mano_vertex_t);
    const UINT offset = 0U;

    context->lpVtbl->IASetVertexBuffers(context, 0U, 1U, &states->vertex_buffer,
                                        &stride, &offset);

    context->lpVtbl->IASetIndexBuffer(context, states->index_buffer,
                                      DXGI_FORMAT_R32_UINT, 0U);

    return MANO_OK;
}

void mano_d3d11_states_use_pipeline(mano_d3d11_states_t *states,
                                    mano_pipeline_t kind,
                                    mano_pixel_size_t surface) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    (void)kind;

    ID3D11DeviceContext *context = states->context;

    if (states->current_pipeline != MANO_PIPELINE_UI) {
        context->lpVtbl->VSSetShader(context, states->vertex_shader, NULL, 0U);
        context->lpVtbl->PSSetShader(context, states->pixel_shader, NULL, 0U);

        context->lpVtbl->PSSetConstantBuffers(context, 1U, 1U,
                                              &states->fragment_uniforms);

        states->current_pipeline = MANO_PIPELINE_UI;
    }

    const float screen[4] = {(float)surface.width, (float)surface.height, 0.0F,
                             0.0F};

    update_uniforms(states, states->vertex_uniforms, screen);
}

void mano_d3d11_states_set_clip(mano_d3d11_states_t *states, const float *rect,
                                size_t rect_count) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    float bounds[4] = {0.0F, 0.0F, 0.0F, 0.0F};

    if (rect != NULL) {
        const size_t available = rect_count < 4U ? rect_count : 4U;

        for (size_t index = 0U; index < available; ++index) {
            bounds[index] = rect[index];
        }
    }

    if (states->clip_set &&
        memcmp(bounds, states->clip_rect, sizeof(bounds)) == 0) {
        return;
    }

    memcpy(states->clip_rect, bounds, sizeof(bounds));
    upload_fragment_uniforms(states);

    const D3D11_RECT region = {.left = (LONG)bounds[0],
                               .top = (LONG)bounds[1],
                               .right = (LONG)(bounds[0] + bounds[2]),
                               .bottom = (LONG)(bounds[1] + bounds[3])};

    states->context->lpVtbl->RSSetScissorRects(states->context, 1U, &region);
    states->clip_set = true;
}

void mano_d3d11_states_set_text_mode(mano_d3d11_states_t *states, bool sdf) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    if (states->text_mode == sdf) {
        return;
    }

    states->text_mode = sdf;
    upload_fragment_uniforms(states);
}

void mano_d3d11_states_set_crossfade(mano_d3d11_states_t *states,
                                     const float *params, size_t param_count) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    const bool on = params != NULL && param_count == MANO_CROSSFADE_PARAM_COUNT;

    const bool equal = on && memcmp(params, states->crossfade_values,
                                    sizeof(states->crossfade_values)) == 0;

    if (on == states->crossfade_on && (!on || equal)) {
        return;
    }

    if (on) {
        memcpy(states->crossfade_values, params,
               sizeof(states->crossfade_values));
    } else {
        memset(states->crossfade_values, 0, sizeof(states->crossfade_values));
    }

    states->crossfade_on = on;
    upload_fragment_uniforms(states);
}

// The handles are COM interface pointers the backend round-trips through
// `uintptr_t`; `memcpy` moves the bits without an integer-to-pointer cast that
// the analyzer would flag on every bind.
static ID3D11ShaderResourceView *view_from_handle(uintptr_t handle) {
    ID3D11ShaderResourceView *view = NULL;

    _Static_assert(sizeof(view) == sizeof(handle),
                   "COM pointers and uintptr_t must share a size");

    memcpy(&view, &handle, sizeof(view));
    return view;
}

void mano_d3d11_states_bind_texture(mano_d3d11_states_t *states,
                                    mano_texture_binding_t binding) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    ID3D11ShaderResourceView *view = view_from_handle(binding.handle);

    states->context->lpVtbl->PSSetShaderResources(states->context, binding.slot,
                                                  1U, &view);
}

void mano_d3d11_states_draw(mano_d3d11_states_t *states, size_t first_index,
                            uint32_t count) {
    if (states == NULL || states->context == NULL) {
        return;
    }

    states->context->lpVtbl->DrawIndexed(states->context, count,
                                         (UINT)first_index, 0U);
}

uintptr_t mano_d3d11_states_texture_create(mano_d3d11_states_t *states,
                                           mano_texture_format_t format,
                                           const uint8_t *pixels,
                                           mano_pixel_size_t surface) {
    if (states == NULL || states->device == NULL || pixels == NULL ||
        surface.width <= 0 || surface.height <= 0) {
        return 0U;
    }

    const DXGI_FORMAT dxgi = dxgi_format(format);

    D3D11_TEXTURE2D_DESC description;
    memset(&description, 0, sizeof(description));
    description.Width = (UINT)surface.width;
    description.Height = (UINT)surface.height;
    description.MipLevels = 1U;
    description.ArraySize = 1U;
    description.Format = dxgi;
    description.SampleDesc.Count = 1U;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initial;
    memset(&initial, 0, sizeof(initial));
    initial.pSysMem = pixels;
    initial.SysMemPitch = (UINT)surface.width * texel_bytes(format);

    ID3D11Texture2D *texture = NULL;

    if (FAILED(states->device->lpVtbl->CreateTexture2D(
            states->device, &description, &initial, &texture))) {
        log_two(mano_i18n_embedded_key_logD3dTextureFailed,
                (unsigned int)surface.width, (unsigned int)surface.height);

        return 0U;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC view_description;
    memset(&view_description, 0, sizeof(view_description));
    view_description.Format = dxgi;
    view_description.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view_description.Texture2D.MostDetailedMip = 0U;
    view_description.Texture2D.MipLevels = 1U;

    ID3D11ShaderResourceView *created = NULL;

    const HRESULT result = states->device->lpVtbl->CreateShaderResourceView(
        states->device, (ID3D11Resource *)texture, &view_description, &created);

    MANO_D3D11_RELEASE(texture);

    if (FAILED(result)) {
        log_one(mano_i18n_embedded_key_logD3dSrvFailed, (unsigned int)result);
        return 0U;
    }

    uintptr_t handle = 0U;
    memcpy(&handle, &created, sizeof(handle));
    return handle;
}

void mano_d3d11_states_texture_destroy(uintptr_t handle) {
    ID3D11ShaderResourceView *view = view_from_handle(handle);

    if (view == NULL) {
        return;
    }

    ID3D11Resource *resource = NULL;
    view->lpVtbl->GetResource(view, &resource);

    if (resource != NULL) {
        resource->lpVtbl->Release(resource);
    }

    view->lpVtbl->Release(view);
}

mano_status_t mano_d3d11_states_texture_update(mano_d3d11_states_t *states,
                                               uintptr_t handle,
                                               mano_texture_format_t format,
                                               mano_texture_rect_t region,
                                               const uint8_t *pixels) {
    if (states == NULL || states->context == NULL || handle == 0U ||
        pixels == NULL) {
        return MANO_ERR_INVALID;
    }

    ID3D11ShaderResourceView *view = view_from_handle(handle);
    ID3D11Resource *resource = NULL;
    view->lpVtbl->GetResource(view, &resource);

    ID3D11Texture2D *texture = NULL;

    if (resource != NULL) {
        (void)resource->lpVtbl->QueryInterface(resource, &IID_ID3D11Texture2D,
                                               MANO_D3D11_COM_OUT(&texture));

        resource->lpVtbl->Release(resource);
    }

    if (texture == NULL) {
        log_two(mano_i18n_embedded_key_logD3dTextureUpdateFailed,
                (unsigned int)region.width, (unsigned int)region.height);

        return MANO_ERR_STATE;
    }

    D3D11_BOX box;
    memset(&box, 0, sizeof(box));
    box.left = (UINT)region.x;
    box.top = (UINT)region.y;
    box.front = 0U;
    box.right = (UINT)region.x + region.width;
    box.bottom = (UINT)region.y + region.height;
    box.back = 1U;

    states->context->lpVtbl->UpdateSubresource(
        states->context, (ID3D11Resource *)texture, 0U, &box, pixels,
        region.width * texel_bytes(format), 0U);

    MANO_D3D11_RELEASE(texture);
    return MANO_OK;
}

uint32_t mano_d3d11_states_warmup_steps(void) { return 1U; }

void mano_d3d11_states_warmup_step(mano_d3d11_states_t *states, uint32_t step) {
    if (states == NULL || states->context == NULL || step > 0U) {
        return;
    }

    const float clip[4] = {0.0F, 0.0F, 800.0F, 600.0F};
    const mano_pixel_size_t surface = {.width = 800, .height = 600};

    (void)mano_d3d11_states_upload_stream(
        states, MANO_D3D11_WARMUP_VERTICES, sizeof(MANO_D3D11_WARMUP_VERTICES),
        MANO_D3D11_WARMUP_INDICES, sizeof(MANO_D3D11_WARMUP_INDICES));

    mano_d3d11_states_use_pipeline(states, MANO_PIPELINE_UI, surface);
    mano_d3d11_states_set_clip(states, clip, 4U);
    bind_all_samplers(states);

    states->context->lpVtbl->OMSetBlendState(states->context, states->blend,
                                             NULL, 0xFFFFFFFFU);

    states->context->lpVtbl->OMSetDepthStencilState(
        states->context, states->depth_state_off, 0U);

    mano_d3d11_states_draw(states, 0U, 6U);
}

void mano_d3d11_states_shutdown(mano_d3d11_states_t *states) {
    if (states == NULL) {
        return;
    }

    MANO_D3D11_RELEASE(states->vertex_buffer);
    MANO_D3D11_RELEASE(states->index_buffer);
    MANO_D3D11_RELEASE(states->vertex_uniforms);
    MANO_D3D11_RELEASE(states->fragment_uniforms);
    MANO_D3D11_RELEASE(states->vertex_shader);
    MANO_D3D11_RELEASE(states->pixel_shader);
    MANO_D3D11_RELEASE(states->input_layout);
    MANO_D3D11_RELEASE(states->rasterizer);
    MANO_D3D11_RELEASE(states->blend);
    MANO_D3D11_RELEASE(states->depth_state_off);
    MANO_D3D11_RELEASE(states->sampler);

    // A later initialize() starts from a cleared context, so the caches must
    // not claim bindings and uploads that no longer exist.
    states->vertex_capacity = 0U;
    states->index_capacity = 0U;
    states->current_pipeline = MANO_PIPELINE_NONE;
    states->clip_set = false;
    states->text_mode = false;
    states->crossfade_on = false;
    memset(states->crossfade_values, 0, sizeof(states->crossfade_values));
}

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_states_stub;

#endif
