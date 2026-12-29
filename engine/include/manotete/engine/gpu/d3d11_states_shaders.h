#ifndef MANO_ENGINE_GPU_D3D11_STATES_SHADERS_H
#define MANO_ENGINE_GPU_D3D11_STATES_SHADERS_H

#if defined(_WIN32)

#include <stdint.h>

#include <d3d11.h>

#include "manotete/engine/gpu/renderer_types.h"

/// The four corners of the full-screen quad the warm-up step draws once, so
/// the pipeline the first frame needs is compiled before the loading screen
/// closes. Laid out as a UI vertex so the normal vertex stream carries it.
extern const mano_vertex_t MANO_D3D11_WARMUP_VERTICES[4];

/// The two triangles covering the warm-up quad, as indices into
/// `MANO_D3D11_WARMUP_VERTICES`.
extern const uint32_t MANO_D3D11_WARMUP_INDICES[6];

/// The input layout of one `mano_vertex_t`: position, texture
/// coordinate, colour, shape, radii and stroke, in vertex field order.
extern const D3D11_INPUT_ELEMENT_DESC MANO_D3D11_INPUT_ELEMENTS[6];

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_STATES_SHADERS_H
