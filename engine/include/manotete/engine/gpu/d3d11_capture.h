#ifndef MANO_ENGINE_GPU_D3D11_CAPTURE_H
#define MANO_ENGINE_GPU_D3D11_CAPTURE_H

#if defined(_WIN32)

#include <stdbool.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/renderer_types.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
typedef struct ID3D11DepthStencilView ID3D11DepthStencilView;
typedef struct ID3D11Device ID3D11Device;
typedef struct ID3D11DeviceContext ID3D11DeviceContext;
typedef struct ID3D11RenderTargetView ID3D11RenderTargetView;

/// The offscreen framebuffers a capture draws into. The handle is opaque; it
/// owns the color, stencil and staging textures and releases them when ended.
/// It exists from `begin` until `end`, and only the frames between
/// `frame_begin` and `frame_end` render into it.
typedef struct mano_d3d11_capture_surface mano_d3d11_capture_surface_t;

/// Allocates an inactive capture surface.
/// @return The new handle, or NULL when it cannot be allocated.
mano_d3d11_capture_surface_t *mano_d3d11_capture_surface_create(void);

/// Releases the capture resources without touching the context bindings and
/// then releases the handle; NULL is a no-op.
void mano_d3d11_capture_surface_destroy(mano_d3d11_capture_surface_t *surface);

/// Allocates the offscreen RGBA8 color, stencil and readback resources for
/// `size`, replacing any previous ones. An active surface is unbound from
/// `context` first.
/// @return False when the device rejects any resource.
bool mano_d3d11_capture_surface_begin(mano_d3d11_capture_surface_t *surface,
                                      ID3D11Device *device,
                                      ID3D11DeviceContext *context,
                                      mano_pixel_size_t size);

/// Releases the offscreen resources after unbinding them from `context`; an
/// inactive surface is untouched.
void mano_d3d11_capture_surface_end(mano_d3d11_capture_surface_t *surface,
                                    ID3D11DeviceContext *context);

/// Releases the offscreen resources without touching the context bindings,
/// which suits a teardown that clears the context anyway.
void mano_d3d11_capture_surface_release(mano_d3d11_capture_surface_t *surface);

/// Reads the frame drawn into the capture target back as tightly packed
/// top-left RGBA8 rows.
/// @param surface Capture surface handle.
/// @param context Immediate context the readback runs on.
/// @param size Receives the captured pixel size on success; unchanged on
/// failure.
/// @return OK and the pixels, which the caller releases with `free`;
/// ERR_INVALID for a NULL surface, context or out parameter, ERR_STATE when no
/// frame was drawn or the readback cannot be mapped, or ERR_ALLOC. NULL/0
/// accompanies every failure.
mano_bytes_result_t
mano_d3d11_capture_surface_read(mano_d3d11_capture_surface_t *surface,
                                ID3D11DeviceContext *context,
                                mano_pixel_size_t *size);

/// @return True once `begin` allocated the capture resources.
bool mano_d3d11_capture_surface_active(
    const mano_d3d11_capture_surface_t *surface);

/// @return True while a capture frame is bound to the surface.
bool mano_d3d11_capture_surface_frame_bound(
    const mano_d3d11_capture_surface_t *surface);

/// Marks the frames drawn next as capture frames, so the output resolves its
/// render target to this surface.
/// @return False when no capture target exists.
bool mano_d3d11_capture_surface_frame_begin(
    mano_d3d11_capture_surface_t *surface);

/// Closes the offscreen frame opened by `frame_begin`; safe to call
/// repeatedly.
void mano_d3d11_capture_surface_frame_end(
    mano_d3d11_capture_surface_t *surface);

/// Records whether a frame has been drawn into the capture target, which
/// gates `read`: a target that never received a frame has nothing to copy
/// back. `begin` clears the flag.
void mano_d3d11_capture_surface_mark_drawn(
    mano_d3d11_capture_surface_t *surface, bool drawn);

/// @return The render target view of the capture color texture, or NULL while
/// inactive or unbound.
ID3D11RenderTargetView *
mano_d3d11_capture_surface_target(const mano_d3d11_capture_surface_t *surface);

/// @return The depth-stencil view of the capture target, or NULL while
/// inactive.
ID3D11DepthStencilView *mano_d3d11_capture_surface_depth_stencil_view(
    const mano_d3d11_capture_surface_t *surface);

/// @return The capture target size, or zeroes for a NULL or inactive surface.
mano_pixel_size_t
mano_d3d11_capture_surface_size(const mano_d3d11_capture_surface_t *surface);

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_CAPTURE_H
