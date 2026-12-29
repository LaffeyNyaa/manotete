#ifndef MANO_ENGINE_GPU_D3D11_CAPTURE_RESOURCES_H
#define MANO_ENGINE_GPU_D3D11_CAPTURE_RESOURCES_H

#if defined(_WIN32)

#include <stdbool.h>

#include "manotete/engine/gpu/renderer_types.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
typedef struct ID3D11DepthStencilView ID3D11DepthStencilView;
typedef struct ID3D11Device ID3D11Device;
typedef struct ID3D11RenderTargetView ID3D11RenderTargetView;
typedef struct ID3D11Texture2D ID3D11Texture2D;

/// Allocates the Direct3D resources a capture surface is made of: the colour
/// target it draws into, the stencil attachment that clears with it, and the
/// staging texture the readback copies into. Each factory returns the COM
/// objects it created through its out parameters so the capture surface, whose
/// layout is private to `d3d11_capture.c`, keeps sole ownership of them.
///
/// Every factory leaves its out parameters untouched on failure and writes
/// them only when the whole resource was created, so the caller never has to
/// release a half-built pair.

/// Creates the RGBA8 colour texture and its render target view.
/// @param device Device the resources are created on; must not be NULL.
/// @param size Pixel size of the capture target; both sides must be positive.
/// @param color Receives the colour texture on success.
/// @param target Receives the render target view created for `color`.
/// @return False when the device rejects either resource.
bool mano_d3d11_capture_resources_create_color(ID3D11Device *device,
                                               mano_pixel_size_t size,
                                               ID3D11Texture2D **color,
                                               ID3D11RenderTargetView **target);

/// Creates the depth-stencil texture and its view, in the same formats the
/// window path clears.
/// @param device Device the resources are created on; must not be NULL.
/// @param size Pixel size of the capture target; both sides must be positive.
/// @param texture Receives the depth-stencil texture on success.
/// @param view Receives the depth-stencil view created for `texture`.
/// @return False when the device rejects either resource.
bool mano_d3d11_capture_resources_create_depth_stencil(
    ID3D11Device *device, mano_pixel_size_t size, ID3D11Texture2D **texture,
    ID3D11DepthStencilView **view);

/// Creates the CPU-readable staging texture the readback copies into.
/// @param device Device the texture is created on; must not be NULL.
/// @param size Pixel size of the capture target; both sides must be positive.
/// @param staging Receives the staging texture on success.
/// @return False when the device rejects the texture.
bool mano_d3d11_capture_resources_create_staging(ID3D11Device *device,
                                                 mano_pixel_size_t size,
                                                 ID3D11Texture2D **staging);

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_CAPTURE_RESOURCES_H
