#ifndef MANOTETE_ENGINE_GPU_D3D11_CAPTURE_RESOURCES_H
#define MANOTETE_ENGINE_GPU_D3D11_CAPTURE_RESOURCES_H

#include "manotete/engine/gpu/d3d11_capture.h"

namespace manotete::engine::gpu::detail {
/// Allocates the Direct3D resources a capture surface is made of: the colour
/// target it draws into, the stencil attachment that clears with it, and the
/// staging texture the readback copies into.
struct d3d11_capture_resources {
    /// Creates the RGBA8 colour texture and its render target view.
    /// @param device Device the resources are created on; must not be null.
    /// @param surface Surface whose size is read and whose two colour pointers
    /// are filled.
    /// @return False when the device rejects either resource.
    static bool create_color(ID3D11Device *device,
                             d3d11_detail::capture_surface &surface);

    /// Creates the depth-stencil texture and its view, in the same formats the
    /// window path clears.
    /// @param device Device the resources are created on; must not be null.
    /// @param surface Surface whose size is read and whose two stencil pointers
    /// are filled.
    /// @return False when the device rejects either resource.
    static bool create_depth_stencil(ID3D11Device *device,
                                     d3d11_detail::capture_surface &surface);

    /// Creates the CPU-readable staging texture the readback copies into.
    /// @param device Device the texture is created on; must not be null.
    /// @param surface Surface whose size is read and whose `staging` is filled.
    /// @return False when the device rejects the texture.
    static bool create_staging(ID3D11Device *device,
                               d3d11_detail::capture_surface &surface);
};
} // namespace manotete::engine::gpu::detail

#endif // MANOTETE_ENGINE_GPU_D3D11_CAPTURE_RESOURCES_H
