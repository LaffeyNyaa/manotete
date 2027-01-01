#ifndef MANO_ENGINE_GPU_D3D11_OUTPUT_H
#define MANO_ENGINE_GPU_D3D11_OUTPUT_H

#if defined(_WIN32)

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/renderer_types.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
typedef struct ID3D11DepthStencilView ID3D11DepthStencilView;
typedef struct ID3D11Device ID3D11Device;
typedef struct ID3D11DeviceContext ID3D11DeviceContext;
typedef struct ID3D11RenderTargetView ID3D11RenderTargetView;

/// The Direct3D device, the swap chain and the framebuffers of the D3D11
/// backend, together with the device identity the shader cache is keyed on.
/// The handle is opaque; it owns every COM object it creates and releases them
/// when destroyed.
typedef struct mano_d3d11_output mano_d3d11_output_t;

/// Allocates an output that has not created a device yet.
/// @return The new handle, or NULL when it cannot be allocated.
mano_d3d11_output_t *mano_d3d11_output_create(void);

/// Unbinds and releases the framebuffers and the device, then releases the
/// handle; NULL is a no-op.
void mano_d3d11_output_destroy(mano_d3d11_output_t *output);

/// Creates the device, the swap chain for `window` and the framebuffers.
/// @param output Output handle.
/// @param window SDL window whose native handle receives the swap chain.
/// @param vsync Whether a present waits for vertical sync.
/// @return OK, or ERR_STATE when the device or the first framebuffers cannot
/// be created.
mano_status_t mano_d3d11_output_initialize(mano_d3d11_output_t *output,
                                           SDL_Window *window, bool vsync);

/// Resizes the swap chain and recreates the framebuffers when the window size
/// changed.
/// @return OK, or ERR_STATE when this frame cannot be drawn.
mano_status_t mano_d3d11_output_prepare_frame(mano_d3d11_output_t *output,
                                              mano_pixel_size_t surface);

/// Clears the framebuffers for a new frame, or the capture target while a
/// capture frame is bound.
void mano_d3d11_output_clear_frame(mano_d3d11_output_t *output,
                                   mano_pixel_size_t size);

/// Presents the back buffer to the window.
void mano_d3d11_output_present(mano_d3d11_output_t *output);

/// Allocates the offscreen RGBA8 target frames bracketed by
/// `capture_frame_begin` draw into instead of the swap chain.
/// @return OK, or ERR_STATE when the size is out of range or the target cannot
/// be created.
mano_status_t mano_d3d11_output_capture_begin(mano_d3d11_output_t *output,
                                              mano_pixel_size_t surface);

/// Marks the frames drawn next as offscreen capture frames, so the render
/// target and depth views resolve to the capture surface.
/// @return OK, or ERR_STATE when no capture target exists.
mano_status_t
mano_d3d11_output_capture_frame_begin(mano_d3d11_output_t *output);

/// Closes the offscreen frame opened by `capture_frame_begin`; cheap and safe
/// to call repeatedly.
void mano_d3d11_output_capture_frame_end(mano_d3d11_output_t *output);

/// Reads the capture target back as tightly packed top-left RGBA8 rows.
/// @param output Output handle.
/// @param surface Receives the captured pixel size on success; unchanged on
/// failure.
/// @return OK and the pixels, which the caller releases with `free`;
/// ERR_INVALID for a NULL output or out parameter, ERR_STATE before a frame
/// has been drawn into the target or the readback cannot be mapped, or
/// ERR_ALLOC. NULL/0 accompanies every failure.
mano_bytes_result_t mano_d3d11_output_capture_read(mano_d3d11_output_t *output,
                                                   mano_pixel_size_t *surface);

/// Releases the capture target; safe when inactive.
void mano_d3d11_output_capture_end(mano_d3d11_output_t *output);

/// @return The device, valid from a successful `initialize` until
/// `release_device`; borrowed, or NULL for a NULL handle.
ID3D11Device *mano_d3d11_output_device(const mano_d3d11_output_t *output);

/// @return The immediate context paired with the device; borrowed.
ID3D11DeviceContext *
mano_d3d11_output_context(const mano_d3d11_output_t *output);

/// @return The framebuffer of the current frame: the capture target while a
/// capture frame is bound, otherwise the swap chain back buffer. NULL while
/// the swap chain is being resized and when that failed.
ID3D11RenderTargetView *
mano_d3d11_output_render_target(const mano_d3d11_output_t *output);

/// @return The depth view matching the render target of the current frame;
/// NULL while that framebuffer does not exist.
ID3D11DepthStencilView *
mano_d3d11_output_depth_stencil_view(const mano_d3d11_output_t *output);

/// @return The pixel size of the current render target: the capture target
/// while a capture frame is bound, otherwise the swap chain back buffer.
mano_pixel_size_t
mano_d3d11_output_target_size(const mano_d3d11_output_t *output);

/// Loads the shader cache metadata from disk and compares its fingerprint with
/// the current device and shaders.
/// @return OK on a fingerprint match, ERR_NOT_FOUND when no metadata file
/// exists or the fingerprint is stale, ERR_INVALID for a NULL output or an
/// empty cache directory.
mano_status_t mano_d3d11_output_cache_load(mano_d3d11_output_t *output);

/// Writes the shader cache metadata with the current fingerprint.
void mano_d3d11_output_cache_store(mano_d3d11_output_t *output);

/// Drops every pipeline binding to the framebuffers and releases them,
/// including the capture target.
void mano_d3d11_output_unbind_frame(mano_d3d11_output_t *output);

/// Releases the device, context and swap chain; safe to call repeatedly.
void mano_d3d11_output_release_device(mano_d3d11_output_t *output);

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_OUTPUT_H
