#ifndef MANOTETE_ENGINE_GPU_D3D11_STATES_H
#define MANOTETE_ENGINE_GPU_D3D11_STATES_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "manotete/engine/gpu/backend.h"

// The COM interfaces are forward-declared for their pointer types; their
// lifetime is held by AddRef/Release, never by a polymorphic delete.
// NOLINTBEGIN(cppcoreguidelines-virtual-class-destructor) -- COM ABI
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;
// NOLINTEND(cppcoreguidelines-virtual-class-destructor)

namespace manotete::engine::gpu {
/** One pixel-shader texture binding: the slot it fills and the view handle it
    carries. */
struct texture_binding {
    std::uint32_t slot = 0;
    std::uintptr_t handle = 0;
};

/** The shaders, fixed-function states and dynamic buffers of the D3D11 backend,
    created on a device owned by the output. */
class d3d11_states {
  public:
    d3d11_states();
    ~d3d11_states();
    d3d11_states(const d3d11_states &) = delete;
    d3d11_states &operator=(const d3d11_states &) = delete;
    d3d11_states(d3d11_states &&) = delete;
    d3d11_states &operator=(d3d11_states &&) = delete;

    /** Creates every render object on `device` and binds the ones the pipeline
        needs on `context`; neither is owned here. */
    bool create(ID3D11Device *device, ID3D11DeviceContext *context);

    /** Binds the framebuffers of the current frame for drawing. */
    void apply_frame(ID3D11RenderTargetView *target,
                     ID3D11DepthStencilView *depth_stencil_view,
                     int pixel_width, int pixel_height);

    /** Uploads the vertex and index stream for one frame. */
    bool upload_stream(const void *vertices, std::size_t vertex_bytes,
                       const void *indices, std::size_t index_bytes);

    void use_pipeline(pipeline kind, int width, int height);

    /** Clip rectangle in device pixels: x, y, width, height. */
    void set_clip(std::span<const float> rect);

    /** Whether the next geometry samples distance fields as glyph coverage. */
    void set_text_mode(bool sdf);

    /** Feeds the cross-fade part of the fragment block: the blend weight
       followed by the two boxes and the two texture rectangles. An empty span
       turns the path off again, which every ordinary batch asks for. */
    void set_crossfade(std::span<const float> params);

    void bind_texture(const texture_binding &binding);

    void draw(state &frame_state, std::size_t first_index, std::uint32_t count);

    /** Creates a texture for pixels of the given format and returns its view
        handle. */
    std::uintptr_t texture_create(texture_format format,
                                  const std::uint8_t *pixels,
                                  std::uint32_t width, std::uint32_t height);

    static void texture_destroy(std::uintptr_t handle);

    /** Writes tightly packed pixels into a sub-rectangle of a texture. */
    bool texture_update(std::uintptr_t handle, texture_format format,
                        const texture_rect &region, const std::uint8_t *pixels);

    /** How many warm-up steps the pipeline needs before the cache is complete.
     */
    static std::uint32_t warmup_steps();

    void warmup_step(state &frame_state, std::uint32_t step);

    void shutdown();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_D3D11_STATES_H
