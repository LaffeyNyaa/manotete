#ifndef MANOTETE_ENGINE_UI_DRAW_LIST_H
#define MANOTETE_ENGINE_UI_DRAW_LIST_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/** One side of a pixel cross-fade: an image, the box it fills and the ratio of
    the texture it is cropped from. A POD because a call names two of them, and
    two bare adjacent rectangles would let a call hand the outgoing box to the
    incoming side. */
struct image_face {
    gpu::texture_id texture = gpu::texture_none;
    rect area;
    float aspect = 0.0F;
};

/** Collects the triangles of one frame in dp and submits them to the GPU in a
    single vertex stream, batching runs that share a clip rectangle and a
    texture into one draw call. */
class draw_list {
  public:
    draw_list();
    ~draw_list();
    draw_list(draw_list &&list) noexcept;
    draw_list &operator=(draw_list &&list) noexcept;
    draw_list(const draw_list &) = delete;
    draw_list &operator=(const draw_list &) = delete;

    /** Starts a new frame and stores the 1x1 white texture solid fills use. */
    void begin(gpu::texture_id white);

    /** Records the dp viewport the frame is drawn into and its pixel size. The
        rectangle is the window itself in layout coordinates, so a frame that
        keeps the window's protected edges clear passes a viewport whose origin
        lies before (0, 0): the point at the viewport's top-left then lands on
        the window's first pixel and everything at the layout origin lands
        inside the safe area. */
    void set_viewport(const rect &viewport, const pixel_extent &pixels);

    /** Shifts everything recorded since begin() up by this many dp at submit
        time, so the focused input can be lifted above the on-screen keyboard
        without the screen laying itself out again. */
    void set_vertical_pan(float offset);

    /** The current clip rectangle; the whole viewport when nothing is clipped.
     */
    [[nodiscard]] rect clip() const;

    void push_clip(const rect &area);

    void pop_clip();

    void fill(const rect &area, const color &tint);

    void fill_rounded(const rect &area, const color &tint,
                      const corners &radius);

    /** Paints a vertical gradient rectangle with rounded corners. */
    void fill_gradient(const rect &area, const color &top, const color &bottom,
                       const corners &radius);

    void stroke(const rect &area, const color &tint, const corners &radius,
                float thickness);

    /** Paints a texture inside a rectangle, optionally rounded and cropped to
        fill it; `aspect` is the texture width divided by its height, and zero
        stretches the whole texture into the rectangle. */
    void image(gpu::texture_id texture, const rect &area,
               const image_style &style, float aspect);

    /** Blends two images pixel by pixel over the union of their boxes in one
        recorded command, so a pixel both pictures cover keeps the weighted mean
        of their alphas: an expression change then fades only the pixels that
        really differ and never lets the scene through where both are opaque.
        `t` is the share of `current`. A side whose texture is not resolved
       drops out and the other image is painted alone, which is also what a
       blend pushed fully to either end does. The corners stay square, because
       one rounded mask cannot follow two different boxes. */
    void crossfade(const image_face &previous, const image_face &current,
                   const image_style &style, float t);

    /** Paints one glyph from the distance-field text atlas. */
    void glyph(gpu::texture_id texture, const rect &area, float u0, float v0,
               float u1, float v1, const color &tint);

    [[nodiscard]] bool empty() const;

    /** Uploads and draws everything collected since begin() for a frame whose
        dp unit is the given number of pixels. */
    void submit(gpu::renderer &gpu, float scale);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;

    void scale_recorded_vertices(float scale, float pan, const point &origin);
    void gather_chunk();
    bool upload_chunk(gpu::renderer &gpu);

    void draw_chunk_parts(gpu::renderer &gpu, float scale, float pan,
                          const point &origin);
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_DRAW_LIST_H
