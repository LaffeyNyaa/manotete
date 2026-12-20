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
struct draw_list_state {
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
};

/// Clears the frame's recordings so a new begin() starts from nothing.
void reset_draw_list(draw_list_state &state);

/// The active clip rectangle; the whole viewport when nothing is clipped.
rect current_clip(const draw_list_state &state);

/// Converts the recorded dp vertices into device pixels in place, so drawing
/// the same frame twice would scale and pan them twice.
void scale_recorded_vertices(draw_list_state &state, float scale, float pan,
                             const point &origin);

/// Gathers the next chunk of whole triangles into `state.parts` and advances
/// the submit cursors over the batches it consumes.
void gather_chunk(draw_list_state &state);

/// Rebases the chunk's indices onto its first vertex and uploads them with the
/// vertices they address; reports whether the upload succeeded.
bool upload_chunk(draw_list_state &state, gpu::renderer &gpu);

/// Issues the draw calls of the chunks gathered so far.
void draw_chunk_parts(const draw_list_state &state, gpu::renderer &gpu,
                      float scale, float pan, const point &origin);
} // namespace manotete::engine::ui::draw_detail

#endif // MANOTETE_ENGINE_UI_DRAW_LIST_STATE_H
