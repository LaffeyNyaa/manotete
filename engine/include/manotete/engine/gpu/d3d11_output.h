#ifndef MANOTETE_ENGINE_GPU_D3D11_OUTPUT_H
#define MANOTETE_ENGINE_GPU_D3D11_OUTPUT_H

#include <cstdint>
#include <memory>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
// NOLINTBEGIN(cppcoreguidelines-virtual-class-destructor) -- COM ABI
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;
// NOLINTEND(cppcoreguidelines-virtual-class-destructor)

namespace manotete::engine::gpu {
/** The Direct3D device, the swap chain and the framebuffers of the D3D11
    backend, together with the device identity the shader cache is keyed on. */
class d3d11_output {
  public:
    d3d11_output();
    ~d3d11_output();
    d3d11_output(const d3d11_output &) = delete;
    d3d11_output &operator=(const d3d11_output &) = delete;
    d3d11_output(d3d11_output &&) = delete;
    d3d11_output &operator=(d3d11_output &&) = delete;

    bool create(SDL_Window *window, bool vsync);

    /** Resizes the swap chain and recreates the framebuffers when the window
        size changed; false when this frame cannot be drawn. */
    bool prepare_frame(int pixel_width, int pixel_height);

    /** Clears the framebuffers for a new frame, or the capture target while a
        capture frame is bound. */
    void clear_frame(const pixel_size &size);

    void present();

    /** Allocates the offscreen RGBA8 target frames bracketed by
        `capture_frame_begin` draw into instead of the swap chain; false when
        the size is out of range or the target cannot be created. */
    bool capture_begin(int pixel_width, int pixel_height);

    /** Marks the frames drawn next as offscreen capture frames, so the render
        target and depth views resolve to the capture surface; false when no
        capture target exists. */
    bool capture_frame_begin();

    /** Closes the offscreen frame opened by `capture_frame_begin`; cheap and
        safe to call repeatedly. */
    void capture_frame_end();

    /** Reads the capture target back as tightly packed top-left RGBA8 rows;
        false before a frame has been drawn into the target. */
    bool capture_read(std::vector<std::uint8_t> &pixels, int &width,
                      int &height);

    /** Releases the capture target; safe when inactive. */
    void capture_end();

    /** The device and immediate context, valid from a successful create() until
        release_device(); neither is owned here. */
    [[nodiscard]] ID3D11Device *device() const;

    [[nodiscard]] ID3D11DeviceContext *context() const;

    /** The framebuffers of the current frame: the capture target while a
        capture frame is bound, otherwise the swap chain back buffer. Both are
        null while the swap chain is being resized and when that failed. */
    [[nodiscard]] ID3D11RenderTargetView *render_target() const;

    [[nodiscard]] ID3D11DepthStencilView *depth_stencil_view() const;

    /** Pixel size of the current render target: the capture target while a
        capture frame is bound, otherwise the swap chain back buffer. */
    void target_size(pixel_size &size) const;

    /** Loads the shader cache from disk; false when none is usable. */
    bool cache_load();

    void cache_store();

    /** Drops every pipeline binding to the framebuffers and releases them,
        including the capture target. */
    void unbind_frame();

    void release_device();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_D3D11_OUTPUT_H
