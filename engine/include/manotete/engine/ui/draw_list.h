#ifndef MANO_ENGINE_UI_DRAW_LIST_H
#define MANO_ENGINE_UI_DRAW_LIST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/draw_list_types.h"
#include "manotete/engine/ui/types.h"

/// The renderer submission targets; declared here so a widget header that only
/// records geometry never pulls the whole renderer in.
typedef struct mano_renderer mano_renderer_t;

/// Collects the triangles of one frame in dp and submits them to the GPU in a
/// single vertex stream, batching runs that share a clip rectangle and a
/// texture into one draw call. The handle is opaque and owned by the UI
/// context.
typedef struct mano_draw_list mano_draw_list_t;

/// @return An empty draw list, or NULL when it cannot be allocated.
mano_draw_list_t *mano_draw_list_create(void);

/// Releases `list` and the geometry it still holds; NULL is a no-op.
void mano_draw_list_destroy(mano_draw_list_t *list);

/// Starts a new frame and stores the 1x1 white texture solid fills use.
void mano_draw_list_begin(mano_draw_list_t *list, mano_texture_id_t white);

/// Records the dp viewport the frame is drawn into and its pixel size. The
/// rectangle is the whole window laid out in dp, so filling it paints every
/// pixel and it is also the default clip.
void mano_draw_list_set_viewport(mano_draw_list_t *list, mano_rect_t viewport,
                                 mano_pixel_extent_t pixels);

/// Shifts everything recorded since `begin` up by this many dp at submit time,
/// so the focused input can be lifted above the on-screen keyboard without the
/// screen laying itself out again.
void mano_draw_list_set_vertical_pan(mano_draw_list_t *list, float offset);

/// @return Current clip rectangle, or the whole viewport when unclipped.
mano_rect_t mano_draw_list_clip(const mano_draw_list_t *list);

void mano_draw_list_push_clip(mano_draw_list_t *list, mano_rect_t area);

void mano_draw_list_pop_clip(mano_draw_list_t *list);

void mano_draw_list_fill(mano_draw_list_t *list, mano_rect_t area,
                         mano_color_t tint);

void mano_draw_list_fill_rounded(mano_draw_list_t *list, mano_rect_t area,
                                 mano_color_t tint, mano_corners_t radius);

/// Paints a vertical gradient rectangle with rounded corners.
void mano_draw_list_fill_gradient(mano_draw_list_t *list, mano_rect_t area,
                                  mano_color_t top, mano_color_t bottom,
                                  mano_corners_t radius);

void mano_draw_list_stroke(mano_draw_list_t *list, mano_rect_t area,
                           mano_color_t tint, mano_corners_t radius,
                           float thickness);

/// Paints a texture inside a rectangle, optionally rounded and cropped to fill
/// it; `aspect` is the texture width divided by its height, and zero stretches
/// the whole texture into the rectangle.
void mano_draw_list_image(mano_draw_list_t *list, mano_texture_id_t texture,
                          mano_rect_t area, mano_image_style_t style,
                          float aspect);

/// Blends two images pixel by pixel over the union of their boxes in one
/// recorded command, so a pixel both pictures cover keeps the weighted mean of
/// their alphas: an expression change then fades only the pixels that really
/// differ and never lets the scene through where both are opaque. `t` is the
/// share of `current`. A side whose texture is not resolved drops out and the
/// other image is painted alone, which is also what a blend pushed fully to
/// either end does. The corners stay square, because one rounded mask cannot
/// follow two different boxes.
void mano_draw_list_crossfade(mano_draw_list_t *list,
                              mano_image_face_t previous,
                              mano_image_face_t current,
                              mano_image_style_t style, float t);

void mano_draw_list_glyph(mano_draw_list_t *list, mano_texture_id_t texture,
                          mano_rect_t area, float u0, float v0, float u1,
                          float v1, mano_color_t tint);

/// @return True when nothing was recorded this frame.
bool mano_draw_list_empty(const mano_draw_list_t *list);

/// Uploads and draws everything collected since `begin` for a frame whose dp
/// unit is the given number of pixels.
void mano_draw_list_submit(mano_draw_list_t *list, mano_renderer_t *gpu,
                           float scale);

#endif // MANO_ENGINE_UI_DRAW_LIST_H
