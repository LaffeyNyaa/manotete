#ifndef MANO_ENGINE_UI_DRAW_LIST_STATE_TYPES_H
#define MANO_ENGINE_UI_DRAW_LIST_STATE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/rect.h"

/// A quad's texture rectangle; one value keeps the four coordinates out of the
/// same argument group as a texture handle or a scalar.
typedef struct mano_uvs {
    float u0;
    float v0;
    float u1;
    float v1;
} mano_uvs_t;

/// One recorded pixel blend: the two images, the box each fills, the rectangle
/// of its own texture that box maps onto and the share of the incoming side. It
/// travels with the batch because the shader reads it from the uniform block,
/// not from the vertices.
typedef struct mano_crossfade_pair {
    mano_texture_id_t previous;
    mano_texture_id_t current;
    mano_rect_t previous_area;
    mano_rect_t current_area;
    mano_uvs_t previous_uv;
    mano_uvs_t current_uv;
    float mix;
} mano_crossfade_pair_t;

/// One run of indices that share a clip rectangle and a texture, plus the blend
/// it paints; `blend` is only read while `has_blend` holds, which is how a
/// plain batch states that it inherited no cross-fade from the batch before it.
typedef struct mano_batch {
    mano_rect_t clip;
    mano_texture_id_t texture;
    bool has_blend;
    mano_crossfade_pair_t blend;
    bool text;
    size_t first;
    size_t count;
} mano_batch_t;

/// One batch's share of a chunk. A batch on its own can exceed the chunk
/// limits, and only splitting the index stream keeps it drawable.
typedef struct mano_chunk_part {
    size_t batch;
    size_t first;
    size_t count;
} mano_chunk_part_t;

/// The vertices, indices and batches of one frame; each block grows by
/// doubling.
typedef struct mano_vertex_array {
    mano_vertex_t *items;
    size_t count;
    size_t capacity;
} mano_vertex_array_t;

typedef struct mano_index_array {
    uint32_t *items;
    size_t count;
    size_t capacity;
} mano_index_array_t;

typedef struct mano_batch_array {
    mano_batch_t *items;
    size_t count;
    size_t capacity;
} mano_batch_array_t;

typedef struct mano_clip_array {
    mano_rect_t *items;
    size_t count;
    size_t capacity;
} mano_clip_array_t;

typedef struct mano_chunk_part_array {
    mano_chunk_part_t *items;
    size_t count;
    size_t capacity;
} mano_chunk_part_array_t;

/// Everything a draw list records between `begin` and `submit`: the vertices,
/// indices and batches of the frame, the clip stack, and the per-submit cursors
/// that let one batch split across several chunks without tearing a triangle
/// apart. A POD aggregate the owner passes by pointer; `release` frees the
/// blocks it grew.
typedef struct mano_draw_list_state {
    mano_texture_id_t white;
    mano_rect_t viewport;
    int pixel_width;
    int pixel_height;
    float vertical_pan;
    bool submitted;

    /// Set when a block cannot grow: the frame then paints nothing instead of
    /// half of itself, which is what the backup got from a thrown bad_alloc.
    bool failed;

    mano_vertex_array_t vertices;
    mano_index_array_t indices;
    mano_batch_array_t batches;
    mano_clip_array_t clips;
    mano_chunk_part_array_t parts;
    size_t batch_index;
    size_t cursor;
    size_t first_vertex;
    size_t last_vertex;
    size_t index_total;
} mano_draw_list_state_t;

#endif // MANO_ENGINE_UI_DRAW_LIST_STATE_TYPES_H
