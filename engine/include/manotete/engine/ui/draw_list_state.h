#ifndef MANO_ENGINE_UI_DRAW_LIST_STATE_H
#define MANO_ENGINE_UI_DRAW_LIST_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/draw_list_state_types.h"
#include "manotete/engine/ui/draw_list_types.h"
#include "manotete/engine/ui/types.h"

/// The default texture rectangle of a solid fill: the whole 1x1 white texture.
#define MANO_DEFAULT_UV ((mano_uvs_t){0.0F, 0.0F, 0.0F, 0.0F})

/// Zeroes `state` and gives it the backup's initial 1280x720 dp viewport.
void mano_draw_list_state_init(mano_draw_list_state_t *state);

/// Frees the blocks `state` grew; NULL is a no-op.
void mano_draw_list_state_release(mano_draw_list_state_t *state);

/// Drops the recorded geometry but keeps the blocks for the next frame.
void mano_draw_list_state_reset(mano_draw_list_state_t *state);

/// @return Active clip rectangle, or the whole viewport when unclipped.
mano_rect_t
mano_draw_list_state_current_clip(const mano_draw_list_state_t *state);

/// Converts the recorded dp vertices into device pixels in place, so drawing
/// the same frame twice would scale and pan them twice.
void mano_draw_list_state_scale_recorded_vertices(mano_draw_list_state_t *state,
                                                  float scale, float pan);

/// Gathers the next chunk of whole triangles into `parts` and advances the
/// submit cursors over the batches it consumes.
void mano_draw_list_state_gather_chunk(mano_draw_list_state_t *state);

/// Rebases the chunk's indices onto its first vertex and uploads them with the
/// vertices they address.
/// @return OK, ERR_INVALID for a NULL argument or an empty chunk, or the
/// upload's own failure.
mano_status_t mano_draw_list_state_upload_chunk(mano_draw_list_state_t *state,
                                                mano_renderer_t *gpu);

/// Draws every part of the chunk gathered last, each with its own clip, text
/// mode, texture and cross-fade.
void mano_draw_list_state_draw_chunk_parts(const mano_draw_list_state_t *state,
                                           mano_renderer_t *gpu, float scale,
                                           float pan);

/// Closes one batch run; `blend` is NULL for an ordinary batch.
void mano_draw_list_state_record_batch(mano_draw_list_state_t *state,
                                       mano_texture_id_t texture, size_t first,
                                       bool text,
                                       const mano_crossfade_pair_t *blend);

/// @return Index of the appended vertex, or zero once a block failed to grow.
uint32_t mano_draw_list_state_push_vertex(mano_draw_list_state_t *state,
                                          float x, float y, float u, float v,
                                          mano_color_t tint);

/// @return Index of the appended vertex carrying a rounded-rectangle mask.
uint32_t mano_draw_list_state_push_shape_vertex(
    mano_draw_list_state_t *state, float x, float y, float u, float v,
    mano_color_t tint, mano_rect_t area, mano_corners_t radius, float stroke);

void mano_draw_list_state_push_triangle(mano_draw_list_state_t *state,
                                        uint32_t a, uint32_t b, uint32_t c);

/// Appends a textured quad and closes its batch.
void mano_draw_list_state_push_quad(mano_draw_list_state_t *state,
                                    mano_rect_t area, mano_color_t tint,
                                    mano_texture_id_t texture, mano_uvs_t uv,
                                    bool text);

/// Appends the quad of a cross-fade over the union of both boxes and closes a
/// batch that carries `pair`.
void mano_draw_list_state_blend_quad(mano_draw_list_state_t *state,
                                     mano_crossfade_pair_t pair,
                                     mano_color_t tint);

/// Appends a rounded-rectangle quad whose mask is `area`; the quad itself is
/// grown by one dp on every side so the mask's edge can antialias.
void mano_draw_list_state_shape_quad(mano_draw_list_state_t *state,
                                     mano_rect_t area, mano_color_t top,
                                     mano_color_t bottom, mano_corners_t radius,
                                     mano_texture_id_t texture, mano_uvs_t uv,
                                     float stroke);

#endif // MANO_ENGINE_UI_DRAW_LIST_STATE_H
