#ifndef MANOTETE_ENGINE_GPU_D3D11_CAPTURE_H
#define MANOTETE_ENGINE_GPU_D3D11_CAPTURE_H

#include <cstdint>
#include <vector>

#include "manotete/engine/gpu/renderer.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
// NOLINTBEGIN(cppcoreguidelines-virtual-class-destructor) -- COM ABI
struct ID3D11DepthStencilView;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;
struct ID3D11Texture2D;
// NOLINTEND(cppcoreguidelines-virtual-class-destructor)

namespace manotete::engine::gpu::d3d11_detail {
/** The offscreen framebuffers a capture draws into; they exist from
    `capture_surface_begin` until `capture_surface_end`, and only the frames
    between `capture_surface_frame_begin` and `capture_surface_frame_end`
    render into them. */
struct capture_surface {
    ID3D11Texture2D *color = nullptr;
    ID3D11RenderTargetView *target = nullptr;
    ID3D11Texture2D *depth_stencil_texture = nullptr;
    ID3D11DepthStencilView *depth_stencil_view = nullptr;
    ID3D11Texture2D *staging = nullptr;
    int width = 0;
    int height = 0;
    bool active = false;
    bool frame_bound = false;
    bool drawn = false;
};

/** Allocates the offscreen RGBA8 color, stencil and readback resources for
    `size`, replacing any previous ones. */
bool capture_surface_begin(ID3D11Device *device, ID3D11DeviceContext *context,
                           capture_surface &surface, const pixel_size &size);

/** Releases the offscreen resources after unbinding them from `context`. */
void capture_surface_end(ID3D11DeviceContext *context,
                         capture_surface &surface);

/** Releases the offscreen resources without touching the context bindings,
    which suits a teardown that clears the context anyway. */
void capture_surface_release(capture_surface &surface);

/** Reads the frame drawn into the capture target back as tightly packed
    top-left RGBA8 rows; false when no frame was drawn. */
bool capture_surface_read(ID3D11DeviceContext *context,
                          capture_surface &surface,
                          std::vector<std::uint8_t> &pixels, pixel_size &size);
} // namespace manotete::engine::gpu::d3d11_detail

#endif // MANOTETE_ENGINE_GPU_D3D11_CAPTURE_H
