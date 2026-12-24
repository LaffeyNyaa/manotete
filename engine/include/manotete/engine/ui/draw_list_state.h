#ifndef MANOTETE_ENGINE_UI_DRAW_LIST_STATE_H
#define MANOTETE_ENGINE_UI_DRAW_LIST_STATE_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::draw_detail {
/// A quad's texture rectangle; one value keeps the four coordinates out of the
/// same argument group as a texture handle or a scalar.
struct uvs {
    float u0 = 0.0F;
    float v0 = 0.0F;
    float u1 = 0.0F;
    float v1 = 0.0F;
};

inline constexpr uvs default_uv{};

/// One recorded pixel blend: the two images, the box each fills, the rectangle
/// of its own texture that box maps onto and the share of the incoming side. It
/// travels with the batch because the shader reads it from the uniform block,
/// not from the vertices.
struct crossfade_pair {
    gpu::texture_id previous = gpu::texture_none;
    gpu::texture_id current = gpu::texture_none;
    rect previous_area;
    rect current_area;
    uvs previous_uv;
    uvs current_uv;
    float mix = 0.0F;
};

struct batch {
    rect clip;
    gpu::texture_id texture = gpu::texture_none;

    /// The blend this batch paints, absent for every ordinary batch.
    std::optional<crossfade_pair> blend;

    bool text = false;
    std::size_t first = 0;
    std::size_t count = 0;
};

/// One batch's share of a chunk. A batch on its own can exceed the chunk
/// limits, and only splitting the index stream keeps it drawable.
struct chunk_part {
    std::size_t batch = 0;
    std::size_t first = 0;
    std::size_t count = 0;
};

/// Everything a draw list records between begin() and submit(): the vertices,
/// indices and batches of the frame, the clip stack, and the per-submit cursors
/// that let one batch split across several chunks without tearing a triangle
/// apart.
class draw_list_state {
  public:
    gpu::texture_id white = gpu::texture_none;
    rect viewport{.x = 0.0F, .y = 0.0F, .w = 1280.0F, .h = 720.0F};
    int pixel_width = 0;
    int pixel_height = 0;
    float vertical_pan = 0.0F;
    bool submitted = false;
    std::vector<gpu::vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<batch> batches;
    std::vector<rect> clips;
    std::vector<chunk_part> parts;
    std::size_t batch_index = 0;
    std::size_t cursor = 0;
    std::size_t first_vertex = 0;
    std::size_t last_vertex = 0;
    std::size_t index_total = 0;

    void reset_draw_list();

    /// @return Active clip rectangle, or the whole viewport when unclipped.
    [[nodiscard]] rect current_clip() const;

    /// Converts the recorded dp vertices into device pixels in place, so
    /// drawing the same frame twice would scale and pan them twice.
    void scale_recorded_vertices(float scale, float pan);

    /// Gathers the next chunk of whole triangles into `parts` and advances
    /// the submit cursors over the batches it consumes.
    void gather_chunk();

    /// Rebases the chunk's indices onto its first vertex and uploads them with
    /// the vertices they address; reports whether the upload succeeded.
    bool upload_chunk(gpu::renderer &gpu);

    static void draw_chunk_parts(const draw_list_state &state,
                                 gpu::renderer &gpu, float scale, float pan);

    void record_batch(gpu::texture_id texture, std::size_t first, bool text,
                      std::optional<crossfade_pair> blend = std::nullopt);

    std::uint32_t push_vertex(float x, float y, float u, float v,
                              const color &tint);

    std::uint32_t push_shape_vertex(float x, float y, float u, float v,
                                    const color &tint, const rect &area,
                                    const corners &radius, float stroke);

    void push_triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c);

    void push_quad(const rect &area, const color &tint, gpu::texture_id texture,
                   const uvs &uv, bool text = false);

    void blend_quad(const crossfade_pair &pair, const color &tint);

    void shape_quad(const rect &area, const color &top, const color &bottom,
                    const corners &radius, gpu::texture_id texture,
                    const uvs &uv, float stroke);
};
} // namespace manotete::engine::ui::draw_detail

#endif // MANOTETE_ENGINE_UI_DRAW_LIST_STATE_H
