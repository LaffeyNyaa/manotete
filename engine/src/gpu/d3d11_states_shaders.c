#include "manotete/engine/gpu/d3d11_states_shaders.h"

#if defined(_WIN32)

#include <stdint.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <d3d11.h>
#include <windows.h>

#include "manotete/engine/gpu/renderer_types.h"

// A full-screen quad the warm-up step draws once, so the pipeline the first
// frame needs is compiled before the loading screen closes.
const mano_vertex_t MANO_D3D11_WARMUP_VERTICES[4] = {
    {.x = 0.0F,
     .y = 0.0F,
     .u = 0.0F,
     .v = 0.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
    {.x = 800.0F,
     .y = 0.0F,
     .u = 1.0F,
     .v = 0.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
    {.x = 800.0F,
     .y = 600.0F,
     .u = 1.0F,
     .v = 1.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
    {.x = 0.0F,
     .y = 600.0F,
     .u = 0.0F,
     .v = 1.0F,
     .rgba = {255U, 255U, 255U, 0U},
     .shape = {0.0F, 0.0F, 0.0F, 0.0F},
     .radii = {0.0F, 0.0F, 0.0F, 0.0F},
     .stroke = 0.0F},
};

const uint32_t MANO_D3D11_WARMUP_INDICES[6] = {0U, 1U, 2U, 0U, 2U, 3U};

const D3D11_INPUT_ELEMENT_DESC MANO_D3D11_INPUT_ELEMENTS[6] = {
    {.SemanticName = "TEXCOORD",
     .SemanticIndex = 0U,
     .Format = DXGI_FORMAT_R32G32_FLOAT,
     .InputSlot = 0U,
     .AlignedByteOffset = 0U,
     .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
     .InstanceDataStepRate = 0U},
    {.SemanticName = "TEXCOORD",
     .SemanticIndex = 1U,
     .Format = DXGI_FORMAT_R32G32_FLOAT,
     .InputSlot = 0U,
     .AlignedByteOffset = 8U,
     .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
     .InstanceDataStepRate = 0U},
    {.SemanticName = "TEXCOORD",
     .SemanticIndex = 2U,
     .Format = DXGI_FORMAT_R8G8B8A8_UNORM,
     .InputSlot = 0U,
     .AlignedByteOffset = 16U,
     .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
     .InstanceDataStepRate = 0U},
    {.SemanticName = "TEXCOORD",
     .SemanticIndex = 3U,
     .Format = DXGI_FORMAT_R32G32B32A32_FLOAT,
     .InputSlot = 0U,
     .AlignedByteOffset = 20U,
     .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
     .InstanceDataStepRate = 0U},
    {.SemanticName = "TEXCOORD",
     .SemanticIndex = 4U,
     .Format = DXGI_FORMAT_R32G32B32A32_FLOAT,
     .InputSlot = 0U,
     .AlignedByteOffset = 36U,
     .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
     .InstanceDataStepRate = 0U},
    {.SemanticName = "TEXCOORD",
     .SemanticIndex = 5U,
     .Format = DXGI_FORMAT_R32_FLOAT,
     .InputSlot = 0U,
     .AlignedByteOffset = 52U,
     .InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA,
     .InstanceDataStepRate = 0U},
};

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_states_shaders_stub;

#endif
