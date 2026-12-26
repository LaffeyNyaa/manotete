#ifndef MANOTETE_ENGINE_UI_DRAW_LIST_STATE_TYPES_H
#define MANOTETE_ENGINE_UI_DRAW_LIST_STATE_TYPES_H

#include <cstddef>
#include <optional>

#include "manotete/engine/gpu/renderer_types.h"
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
} // namespace manotete::engine::ui::draw_detail

#endif // MANOTETE_ENGINE_UI_DRAW_LIST_STATE_TYPES_H
