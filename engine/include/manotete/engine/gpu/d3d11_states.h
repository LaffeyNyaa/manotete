#ifndef MANO_ENGINE_GPU_D3D11_STATES_H
#define MANO_ENGINE_GPU_D3D11_STATES_H

#if defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/backend_types.h"
#include "manotete/engine/gpu/renderer_types.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
typedef struct ID3D11DepthStencilView ID3D11DepthStencilView;
typedef struct ID3D11Device ID3D11Device;
typedef struct ID3D11DeviceContext ID3D11DeviceContext;
typedef struct ID3D11RenderTargetView ID3D11RenderTargetView;

/// The shaders, fixed-function states and dynamic buffers of the D3D11
/// backend, created on a device owned by the output. The handle is opaque; it
/// owns every COM object it creates and releases them when shut down.
typedef struct mano_d3d11_states mano_d3d11_states_t;

/// Allocates a states handle that has not created any render object yet.
/// @return The new handle, or NULL when it cannot be allocated.
mano_d3d11_states_t *mano_d3d11_states_create(void);

/// Releases every render object and the handle; NULL is a no-op.
void mano_d3d11_states_destroy(mano_d3d11_states_t *states);

/// Creates every render object on `device` and binds the ones the pipeline
/// needs on `context`; neither is owned here.
/// @return OK, or ERR_STATE when any render object cannot be created.
mano_status_t mano_d3d11_states_initialize(mano_d3d11_states_t *states,
                                           ID3D11Device *device,
                                           ID3D11DeviceContext *context);

/// Binds the framebuffers of the current frame for drawing.
void mano_d3d11_states_apply_frame(mano_d3d11_states_t *states,
                                   ID3D11RenderTargetView *target,
                                   ID3D11DepthStencilView *depth_stencil_view,
                                   mano_pixel_size_t surface);

/// Uploads interleaved vertex and index stream data for one frame.
/// @return OK, or ERR_STATE when either dynamic buffer cannot be mapped.
mano_status_t mano_d3d11_states_upload_stream(mano_d3d11_states_t *states,
                                              const void *vertices,
                                              size_t vertex_bytes,
                                              const void *indices,
                                              size_t index_bytes);

/// Selects the pipeline and its per-frame screen size.
void mano_d3d11_states_use_pipeline(mano_d3d11_states_t *states,
                                    mano_pipeline_t kind,
                                    mano_pixel_size_t surface);

/// @param rect Clip rectangle in device pixels as x, y, width, height; fewer
/// than four floats leaves the missing sides zero.
void mano_d3d11_states_set_clip(mano_d3d11_states_t *states, const float *rect,
                                size_t rect_count);

/// @param sdf Whether the next geometry samples distance fields as glyph
/// coverage.
void mano_d3d11_states_set_text_mode(mano_d3d11_states_t *states, bool sdf);

/// Feeds the cross-fade part of the fragment block: the blend weight followed
/// by the two boxes and the two texture rectangles. A count other than
/// `MANO_CROSSFADE_PARAM_COUNT` turns the path off again, which
/// every ordinary batch asks for.
void mano_d3d11_states_set_crossfade(mano_d3d11_states_t *states,
                                     const float *params, size_t param_count);

/// Binds the texture view a pixel shader slot samples.
void mano_d3d11_states_bind_texture(mano_d3d11_states_t *states,
                                    mano_texture_binding_t binding);

/// Draws `count` indices starting at `first_index`.
void mano_d3d11_states_draw(mano_d3d11_states_t *states, size_t first_index,
                            uint32_t count);

/// Creates a texture for pixels of the given format and returns its view
/// handle, or 0 when the device rejects the texture or its view.
uintptr_t mano_d3d11_states_texture_create(mano_d3d11_states_t *states,
                                           mano_texture_format_t format,
                                           const uint8_t *pixels,
                                           mano_pixel_size_t surface);

/// Releases a view handle returned by `texture_create`.
void mano_d3d11_states_texture_destroy(uintptr_t handle);

/// Writes tightly packed pixels into a sub-rectangle of a texture.
/// @return OK, or ERR_STATE when the handle or pixels are invalid or the
/// texture cannot be resolved from the handle.
mano_status_t mano_d3d11_states_texture_update(mano_d3d11_states_t *states,
                                               uintptr_t handle,
                                               mano_texture_format_t format,
                                               mano_texture_rect_t region,
                                               const uint8_t *pixels);

/// @return How many warm-up steps the states need before the cache is
/// complete.
uint32_t mano_d3d11_states_warmup_steps(void);

/// Executes one warm-up step so pipelines compile without drawing.
void mano_d3d11_states_warmup_step(mano_d3d11_states_t *states, uint32_t step);

/// Releases every render object and resets the caches that claimed bindings.
void mano_d3d11_states_shutdown(mano_d3d11_states_t *states);

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_STATES_H
