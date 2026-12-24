#include "manotete/engine/gpu/d3d11_states.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>

#include <SDL3/SDL.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <windows.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/d3d11_common.h"
#include "manotete/engine/i18n/locale.h"

#include "shaders_embedded.h"

namespace manotete::engine::gpu {
namespace {
using d3d11_detail::d3d11_helpers;
using d3d11_detail::iid_of;

DXGI_FORMAT dxgi_format(texture_format format) {
    return format == texture_format::R8 ? DXGI_FORMAT_R8_UNORM
                                        : DXGI_FORMAT_R8G8B8A8_UNORM;
}

UINT texel_bytes(texture_format format) {
    return format == texture_format::R8 ? 1U : 4U;
}

const std::array<vertex, 4> warmup_vertices = {
    {
        {
            .x = 0.0F,
            .y = 0.0F,
            .u = 0.0F,
            .v = 0.0F,
            .rgba = {255, 255, 255, 0},
            .shape = {0.0F, 0.0F, 0.0F, 0.0F},
            .radii = {0.0F, 0.0F, 0.0F, 0.0F},
            .stroke = 0.0F,
        },
        {
            .x = 800.0F,
            .y = 0.0F,
            .u = 1.0F,
            .v = 0.0F,
            .rgba = {255, 255, 255, 0},
            .shape = {0.0F, 0.0F, 0.0F, 0.0F},
            .radii = {0.0F, 0.0F, 0.0F, 0.0F},
            .stroke = 0.0F,
        },
        {
            .x = 800.0F,
            .y = 600.0F,
            .u = 1.0F,
            .v = 1.0F,
            .rgba = {255, 255, 255, 0},
            .shape = {0.0F, 0.0F, 0.0F, 0.0F},
            .radii = {0.0F, 0.0F, 0.0F, 0.0F},
            .stroke = 0.0F,
        },
        {
            .x = 0.0F,
            .y = 600.0F,
            .u = 0.0F,
            .v = 1.0F,
            .rgba = {255, 255, 255, 0},
            .shape = {0.0F, 0.0F, 0.0F, 0.0F},
            .radii = {0.0F, 0.0F, 0.0F, 0.0F},
            .stroke = 0.0F,
        },
    },
};

constexpr std::array<std::uint32_t, 6> warmup_indices = {0, 1, 2, 0, 2, 3};

const std::array<D3D11_INPUT_ELEMENT_DESC, 6> input_elements = {
    {
        {
            .SemanticName = "TEXCOORD",
            .SemanticIndex = 0,
            .Format = DXGI_FORMAT_R32G32_FLOAT,
            .InputSlot = 0,
            .AlignedByteOffset = 0,
            .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
            .InstanceDataStepRate = 0,
        },
        {
            .SemanticName = "TEXCOORD",
            .SemanticIndex = 1,
            .Format = DXGI_FORMAT_R32G32_FLOAT,
            .InputSlot = 0,
            .AlignedByteOffset = 8,
            .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
            .InstanceDataStepRate = 0,
        },
        {
            .SemanticName = "TEXCOORD",
            .SemanticIndex = 2,
            .Format = DXGI_FORMAT_R8G8B8A8_UNORM,
            .InputSlot = 0,
            .AlignedByteOffset = 16,
            .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
            .InstanceDataStepRate = 0,
        },
        {
            .SemanticName = "TEXCOORD",
            .SemanticIndex = 3,
            .Format = DXGI_FORMAT_R32G32B32A32_FLOAT,
            .InputSlot = 0,
            .AlignedByteOffset = 20,
            .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
            .InstanceDataStepRate = 0,
        },
        {
            .SemanticName = "TEXCOORD",
            .SemanticIndex = 4,
            .Format = DXGI_FORMAT_R32G32B32A32_FLOAT,
            .InputSlot = 0,
            .AlignedByteOffset = 36,
            .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
            .InstanceDataStepRate = 0,
        },
        {
            .SemanticName = "TEXCOORD",
            .SemanticIndex = 5,
            .Format = DXGI_FORMAT_R32_FLOAT,
            .InputSlot = 0,
            .AlignedByteOffset = 52,
            .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
            .InstanceDataStepRate = 0,
        },
    },
};
} // namespace

struct d3d11_states::impl {
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;

    ID3D11Buffer *vertex_buffer = nullptr;
    std::size_t vertex_capacity = 0;
    ID3D11Buffer *index_buffer = nullptr;
    std::size_t index_capacity = 0;

    ID3D11Buffer *vertex_uniforms = nullptr;
    ID3D11Buffer *fragment_uniforms = nullptr;

    ID3D11VertexShader *vertex_shader = nullptr;
    ID3D11PixelShader *pixel_shader = nullptr;
    ID3D11InputLayout *input_layout = nullptr;
    ID3D11BlendState *blend = nullptr;
    ID3D11DepthStencilState *depth_state_off = nullptr;
    ID3D11RasterizerState *rasterizer = nullptr;
    ID3D11SamplerState *sampler = nullptr;

    pipeline current_pipeline = pipeline::None;

    std::array<float, 4> clip_rect = {0.0F, 0.0F, 0.0F, 0.0F};
    bool clip_set = false;
    bool text_mode = false;

    /// The cross-fade part of the fragment block, kept so a run of batches that
    /// blend the same way uploads once. Cleared when the path turns off,
    /// because a constant buffer created without initial data holds whatever
    /// the driver left there.
    std::array<float, crossfade_param_count> crossfade_values = {};

    bool crossfade_on = false;

    [[nodiscard]] ID3D11DepthStencilState *create_depth_state() const;

    bool create_blend_state();
    bool create_rasterizer();
    bool create_sampler();
    bool create_input_layout();
    bool create_shaders();
    bool create_uniform_buffers();

    bool ensure_buffer(ID3D11Buffer **buffer, std::size_t *capacity,
                       std::size_t bytes, D3D11_BIND_FLAG bind_flags) const;

    void update_uniforms(ID3D11Buffer *buffer, const float *values) const;

    /// Across every slot the shader's samplers can land on: the cross-fade
    /// path samples a second image, and an unset sampler register is undefined
    /// rather than a default filter.
    void bind_all_samplers() const {
        const std::array<ID3D11SamplerState *, 3> samplers = {
            sampler,
            sampler,
            sampler,
        };

        context->PSSetSamplers(0, static_cast<UINT>(samplers.size()),
                               samplers.data());
    }

    void upload_fragment_uniforms() {
        std::array<float, 28> values = {
            clip_rect.at(0),
            clip_rect.at(1),
            clip_rect.at(2),
            clip_rect.at(3),
            text_mode ? 1.0F : 0.0F,
            0.0F,
            0.0F,
            0.0F,
        };

        // The block's tail is the blend exactly as its caller composed it, flag
        // and weight included, so turning the path off is one cleared array.
        std::ranges::copy(crossfade_values, values.begin() + 8);

        update_uniforms(fragment_uniforms, values.data());
    }
};

[[nodiscard]] ID3D11DepthStencilState *
d3d11_states::impl::create_depth_state() const {
    D3D11_DEPTH_STENCIL_DESC description{
        .DepthEnable = FALSE,
        .DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO,
        .DepthFunc = D3D11_COMPARISON_ALWAYS,
        .StencilEnable = FALSE,
        .StencilReadMask = 0,
        .StencilWriteMask = 0,

        .FrontFace =
            {
                .StencilFailOp = D3D11_STENCIL_OP_KEEP,
                .StencilDepthFailOp = D3D11_STENCIL_OP_KEEP,
                .StencilPassOp = D3D11_STENCIL_OP_KEEP,
                .StencilFunc = D3D11_COMPARISON_NEVER,
            },
        .BackFace =
            {
                .StencilFailOp = D3D11_STENCIL_OP_KEEP,
                .StencilDepthFailOp = D3D11_STENCIL_OP_KEEP,
                .StencilPassOp = D3D11_STENCIL_OP_KEEP,
                .StencilFunc = D3D11_COMPARISON_NEVER,
            },
    };

    ID3D11DepthStencilState *created = nullptr;

    if (FAILED(device->CreateDepthStencilState(&description, &created))) {
        core::log_error(i18n::key::logD3dDepthStencilStateFailed);
        return nullptr;
    }

    return created;
}

bool d3d11_states::impl::ensure_buffer(ID3D11Buffer **buffer,
                                       std::size_t *capacity, std::size_t bytes,
                                       D3D11_BIND_FLAG bind_flags) const {
    if (*buffer != nullptr && bytes <= *capacity) {
        return true;
    }

    d3d11_helpers::release(*buffer);

    D3D11_BUFFER_DESC description{};
    description.ByteWidth = static_cast<UINT>(bytes);
    description.Usage = D3D11_USAGE_DYNAMIC;
    description.BindFlags = bind_flags;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(device->CreateBuffer(&description, nullptr, buffer))) {
        *capacity = 0;
        return false;
    }

    *capacity = bytes;
    return true;
}

void d3d11_states::impl::update_uniforms(ID3D11Buffer *buffer,
                                         const float *values) const {
    context->UpdateSubresource(buffer, 0, nullptr, values, 0, 0);
}

d3d11_states::d3d11_states() : impl_(std::make_unique<impl>()) {}

d3d11_states::~d3d11_states() { shutdown(); }

bool d3d11_states::impl::create_blend_state() {
    const D3D11_RENDER_TARGET_BLEND_DESC ui_target{
        .BlendEnable = TRUE,
        .SrcBlend = D3D11_BLEND_ONE,
        .DestBlend = D3D11_BLEND_INV_SRC_ALPHA,
        .BlendOp = D3D11_BLEND_OP_ADD,
        .SrcBlendAlpha = D3D11_BLEND_ONE,
        .DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA,
        .BlendOpAlpha = D3D11_BLEND_OP_ADD,
        .RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL,
    };

    D3D11_BLEND_DESC description{
        .AlphaToCoverageEnable = FALSE,
        .IndependentBlendEnable = FALSE,

        .RenderTarget =
            {
                ui_target,
                ui_target,
                ui_target,
                ui_target,
                ui_target,
                ui_target,
                ui_target,
                ui_target,
            },
    };

    if (FAILED(device->CreateBlendState(&description, &blend))) {
        core::log_error(i18n::key::logD3dBlendStateFailed);
        return false;
    }

    return true;
}

bool d3d11_states::impl::create_rasterizer() {
    D3D11_RASTERIZER_DESC description{
        .FillMode = D3D11_FILL_SOLID,
        .CullMode = D3D11_CULL_NONE,
        .FrontCounterClockwise = FALSE,
        .DepthBias = 0,
        .DepthBiasClamp = 0.0F,
        .SlopeScaledDepthBias = 0.0F,
        .DepthClipEnable = TRUE,
        .ScissorEnable = FALSE,
        .MultisampleEnable = FALSE,
        .AntialiasedLineEnable = FALSE,
    };

    if (FAILED(device->CreateRasterizerState(&description, &rasterizer))) {
        core::log_error(i18n::key::logD3dRasterizerStateFailed);
        return false;
    }

    return true;
}

bool d3d11_states::impl::create_sampler() {
    D3D11_SAMPLER_DESC description{
        .Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT,
        .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP,
        .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP,
        .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP,
        .MipLODBias = 0.0F,
        .MaxAnisotropy = 0,
        .ComparisonFunc = D3D11_COMPARISON_NEVER,
        .BorderColor = {0.0F, 0.0F, 0.0F, 0.0F},

        .MinLOD = 0.0F,
        .MaxLOD = D3D11_FLOAT32_MAX,
    };

    if (FAILED(device->CreateSamplerState(&description, &sampler))) {
        core::log_error(i18n::key::logD3dSamplerStateFailed);
        return false;
    }

    return true;
}

bool d3d11_states::impl::create_input_layout() {
    const HRESULT result = device->CreateInputLayout(
        input_elements.data(), static_cast<UINT>(std::size(input_elements)),
        static_cast<const void *>(shaders::ui_vert_cso),
        shaders::ui_vert_cso_size, &input_layout);

    if (FAILED(result)) {
        core::log_error(i18n::key::logD3dInputLayoutFailed,
                        static_cast<unsigned>(result));

        return false;
    }

    context->IASetInputLayout(input_layout);
    return true;
}

bool d3d11_states::impl::create_shaders() {
    const HRESULT vertex_result = device->CreateVertexShader(
        static_cast<const void *>(shaders::ui_vert_cso),
        shaders::ui_vert_cso_size, nullptr, &vertex_shader);

    const HRESULT pixel_result =
        device->CreatePixelShader(static_cast<const void *>(shaders::ui_cso),
                                  shaders::ui_cso_size, nullptr, &pixel_shader);

    if (FAILED(vertex_result) || FAILED(pixel_result)) {
        core::log_error(i18n::key::logD3dShadersFailed,
                        static_cast<unsigned>(vertex_result),
                        static_cast<unsigned>(pixel_result));

        return false;
    }

    return true;
}

bool d3d11_states::impl::create_uniform_buffers() {
    D3D11_BUFFER_DESC uniforms{};
    uniforms.Usage = D3D11_USAGE_DEFAULT;
    uniforms.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    uniforms.ByteWidth = 16;

    if (FAILED(device->CreateBuffer(&uniforms, nullptr, &vertex_uniforms))) {
        core::log_error(i18n::key::logUniformBuffersFailed);
        return false;
    }

    // Seven vec4s: the clip rectangle, the text parameters and the five the
    // cross-fade path reads.
    uniforms.ByteWidth = static_cast<UINT>(sizeof(float) * 28);

    if (FAILED(device->CreateBuffer(&uniforms, nullptr, &fragment_uniforms))) {
        core::log_error(i18n::key::logUniformBuffersFailed);
        return false;
    }

    context->VSSetConstantBuffers(0, 1, &vertex_uniforms);
    return true;
}

bool d3d11_states::create(ID3D11Device *device, ID3D11DeviceContext *context) {
    impl_->device = device;
    impl_->context = context;

    if (!impl_->create_blend_state()) {
        return false;
    }

    impl_->depth_state_off = impl_->create_depth_state();

    if (impl_->depth_state_off == nullptr) {
        return false;
    }

    if (!impl_->create_rasterizer() || !impl_->create_sampler() ||
        !impl_->create_input_layout() || !impl_->create_shaders() ||
        !impl_->create_uniform_buffers()) {
        return false;
    }

    return true;
}

std::uintptr_t d3d11_states::texture_create(texture_format format,
                                            const std::uint8_t *pixels,
                                            pixel_size surface) {
    const DXGI_FORMAT dxgi = dxgi_format(format);

    D3D11_TEXTURE2D_DESC description{};
    description.Width = static_cast<UINT>(surface.width);
    description.Height = static_cast<UINT>(surface.height);
    description.MipLevels = 1;
    description.ArraySize = 1;
    description.Format = dxgi;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = pixels;

    initial.SysMemPitch =
        static_cast<UINT>(surface.width) * texel_bytes(format);

    ID3D11Texture2D *texture = nullptr;

    if (FAILED(
            impl_->device->CreateTexture2D(&description, &initial, &texture))) {
        core::log_error(i18n::key::logD3dTextureFailed,
                        static_cast<unsigned>(surface.width),
                        static_cast<unsigned>(surface.height));

        return 0;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = dxgi;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    // NOLINTBEGIN(cppcoreguidelines-pro-type-union-access) -- D3D11 SRV
    // descriptor union
    view.Texture2D.MostDetailedMip = 0;
    view.Texture2D.MipLevels = 1;
    // NOLINTEND(cppcoreguidelines-pro-type-union-access)

    ID3D11ShaderResourceView *view_pointer = nullptr;

    const HRESULT result =
        impl_->device->CreateShaderResourceView(texture, &view, &view_pointer);

    texture->Release();

    if (FAILED(result)) {
        core::log_error(i18n::key::logD3dSrvFailed,
                        static_cast<unsigned>(result));

        return 0;
    }

    return std::bit_cast<std::uintptr_t>(view_pointer);
}

void d3d11_states::texture_destroy(std::uintptr_t handle) {
    auto *view = std::bit_cast<ID3D11ShaderResourceView *>(handle);

    if (view == nullptr) {
        return;
    }

    ID3D11Resource *resource = nullptr;
    view->GetResource(&resource);

    if (resource != nullptr) {
        resource->Release();
    }

    view->Release();
}

bool d3d11_states::texture_update(std::uintptr_t handle, texture_format format,
                                  const texture_rect &region,
                                  const std::uint8_t *pixels) {
    auto *view = std::bit_cast<ID3D11ShaderResourceView *>(handle);

    if (view == nullptr || pixels == nullptr) {
        return false;
    }

    ID3D11Resource *resource = nullptr;
    view->GetResource(&resource);

    ID3D11Texture2D *texture = nullptr;

    if (resource != nullptr) {
        resource->QueryInterface(iid_of<ID3D11Texture2D>(),
                                 d3d11_helpers::com_out(&texture));

        resource->Release();
    }

    if (texture == nullptr) {
        core::log_error(i18n::key::logD3dTextureUpdateFailed, region.width,
                        region.height);

        return false;
    }

    D3D11_BOX box{};
    box.left = static_cast<UINT>(region.x);
    box.top = static_cast<UINT>(region.y);
    box.front = 0;
    box.right = static_cast<UINT>(region.x) + region.width;
    box.bottom = static_cast<UINT>(region.y) + region.height;
    box.back = 1;

    impl_->context->UpdateSubresource(texture, 0, &box, pixels,
                                      region.width * texel_bytes(format), 0);

    texture->Release();
    return true;
}

void d3d11_states::apply_frame(ID3D11RenderTargetView *target,
                               ID3D11DepthStencilView *depth_stencil_view,
                               pixel_size surface) {
    const D3D11_VIEWPORT viewport = {
        .TopLeftX = 0.0F,
        .TopLeftY = 0.0F,
        .Width = static_cast<float>(surface.width),
        .Height = static_cast<float>(surface.height),
        .MinDepth = 0.0F,
        .MaxDepth = 1.0F,
    };

    impl_->context->RSSetViewports(1, &viewport);
    impl_->context->RSSetState(impl_->rasterizer);
    impl_->context->OMSetRenderTargets(1, &target, depth_stencil_view);
    impl_->context->OMSetBlendState(impl_->blend, nullptr, 0xFFFFFFFFU);
    impl_->context->OMSetDepthStencilState(impl_->depth_state_off, 0U);
    impl_->bind_all_samplers();

    impl_->context->IASetPrimitiveTopology(
        D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // The frame clear resets the scissor to the full frame, so the first clip
    // of this frame must reach the context again even when it repeats.
    impl_->clip_set = false;
}

bool d3d11_states::upload_stream(const void *vertices, std::size_t vertex_bytes,
                                 const void *indices, std::size_t index_bytes) {
    if (!impl_->ensure_buffer(&impl_->vertex_buffer, &impl_->vertex_capacity,
                              vertex_bytes, D3D11_BIND_VERTEX_BUFFER) ||
        !impl_->ensure_buffer(&impl_->index_buffer, &impl_->index_capacity,
                              index_bytes, D3D11_BIND_INDEX_BUFFER)) {
        return false;
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};

    if (FAILED(impl_->context->Map(impl_->vertex_buffer, 0,
                                   D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        return false;
    }

    std::memcpy(mapped.pData, vertices, vertex_bytes);
    impl_->context->Unmap(impl_->vertex_buffer, 0);

    if (FAILED(impl_->context->Map(impl_->index_buffer, 0,
                                   D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        return false;
    }

    std::memcpy(mapped.pData, indices, index_bytes);
    impl_->context->Unmap(impl_->index_buffer, 0);

    const UINT stride = static_cast<UINT>(sizeof(vertex));
    const UINT offset = 0;

    impl_->context->IASetVertexBuffers(0, 1, &impl_->vertex_buffer, &stride,
                                       &offset);

    impl_->context->IASetIndexBuffer(impl_->index_buffer, DXGI_FORMAT_R32_UINT,
                                     0);

    return true;
}

void d3d11_states::use_pipeline(pipeline kind, pixel_size surface) {
    static_cast<void>(kind);

    if (impl_->current_pipeline != pipeline::Ui) {
        impl_->context->VSSetShader(impl_->vertex_shader, nullptr, 0);
        impl_->context->PSSetShader(impl_->pixel_shader, nullptr, 0);
        ID3D11Buffer *uniforms = impl_->fragment_uniforms;
        impl_->context->PSSetConstantBuffers(1, 1, &uniforms);
        impl_->current_pipeline = pipeline::Ui;
    }

    const std::array<float, 4> screen = {
        static_cast<float>(surface.width),
        static_cast<float>(surface.height),
        0.0F,
        0.0F,
    };

    impl_->update_uniforms(impl_->vertex_uniforms, screen.data());
}

void d3d11_states::set_clip(std::span<const float> rect) {
    std::array<float, 4> bounds{};
    std::ranges::copy(rect.first(4), bounds.begin());

    if (impl_->clip_set && bounds == impl_->clip_rect) {
        return;
    }

    impl_->clip_rect = bounds;
    impl_->upload_fragment_uniforms();

    const D3D11_RECT region{
        .left = static_cast<LONG>(bounds.at(0)),
        .top = static_cast<LONG>(bounds.at(1)),
        .right = static_cast<LONG>(bounds.at(0) + bounds.at(2)),
        .bottom = static_cast<LONG>(bounds.at(1) + bounds.at(3)),
    };

    impl_->context->RSSetScissorRects(1, &region);
    impl_->clip_set = true;
}

void d3d11_states::set_text_mode(bool sdf) {
    if (impl_->text_mode == sdf) {
        return;
    }

    impl_->text_mode = sdf;
    impl_->upload_fragment_uniforms();
}

void d3d11_states::set_crossfade(std::span<const float> params) {
    const bool on = params.size() == crossfade_param_count;

    if (on == impl_->crossfade_on &&
        (!on || std::ranges::equal(params, impl_->crossfade_values))) {
        return;
    }

    if (on) {
        std::ranges::copy(params, impl_->crossfade_values.begin());
    } else {
        impl_->crossfade_values = {};
    }

    impl_->crossfade_on = on;
    impl_->upload_fragment_uniforms();
}

void d3d11_states::bind_texture(const texture_binding &binding) {
    auto *view = std::bit_cast<ID3D11ShaderResourceView *>(binding.handle);
    impl_->context->PSSetShaderResources(binding.slot, 1, &view);
}

void d3d11_states::draw(std::size_t first_index, std::uint32_t count) {
    impl_->context->DrawIndexed(count, static_cast<UINT>(first_index), 0);
}

std::uint32_t d3d11_states::warmup_steps() { return 1; }

void d3d11_states::warmup_step(std::uint32_t step) {
    if (step > 0) {
        return;
    }

    const std::array<float, 4> clip = {0.0F, 0.0F, 800.0F, 600.0F};

    upload_stream(warmup_vertices.data(), sizeof(warmup_vertices),
                  warmup_indices.data(), sizeof(warmup_indices));

    use_pipeline(pipeline::Ui, {.width = 800, .height = 600});
    set_clip(clip);
    impl_->bind_all_samplers();

    impl_->context->OMSetBlendState(impl_->blend, nullptr, 0xFFFFFFFFU);
    impl_->context->OMSetDepthStencilState(impl_->depth_state_off, 0U);
    draw(0, 6);
}

void d3d11_states::shutdown() {
    d3d11_helpers::release(impl_->vertex_buffer);
    d3d11_helpers::release(impl_->index_buffer);
    d3d11_helpers::release(impl_->vertex_uniforms);
    d3d11_helpers::release(impl_->fragment_uniforms);
    d3d11_helpers::release(impl_->vertex_shader);
    d3d11_helpers::release(impl_->pixel_shader);
    d3d11_helpers::release(impl_->input_layout);
    d3d11_helpers::release(impl_->rasterizer);
    d3d11_helpers::release(impl_->blend);
    d3d11_helpers::release(impl_->depth_state_off);
    d3d11_helpers::release(impl_->sampler);

    // A later create() starts from a cleared context, so the caches must not
    // claim bindings and uploads that no longer exist.
    impl_->vertex_capacity = 0;
    impl_->index_capacity = 0;
    impl_->current_pipeline = pipeline::None;
    impl_->clip_set = false;
    impl_->text_mode = false;
    impl_->crossfade_on = false;
    impl_->crossfade_values = {};
}
} // namespace manotete::engine::gpu
