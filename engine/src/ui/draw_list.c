#include "manotete/engine/ui/draw_list.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list_state.h"

// A shape quad is grown by this much on every side so the rounded-rectangle
// mask's edge has room to antialias inside the quad.
static const float SHAPE_MARGIN = 1.0F;

static float smaller(float a, float b) { return a < b ? a : b; }

static float larger(float a, float b) { return a > b ? a : b; }

static float clamp_between(float value, float low, float high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

static bool grow_block(void **items, size_t *capacity, size_t count,
                       size_t item_size) {
    if (count < *capacity) {
        return true;
    }

    size_t next = *capacity == 0U ? 64U : *capacity * 2U;

    while (next <= count) {
        next *= 2U;
    }

    void *grown = realloc(*items, next * item_size);

    if (grown == NULL) {
        return false;
    }

    *items = grown;
    *capacity = next;
    return true;
}

static bool push_vertex_slot(mano_draw_list_state_t *state,
                             mano_vertex_t **slot) {
    if (!grow_block((void **)&state->vertices.items, &state->vertices.capacity,
                    state->vertices.count, sizeof(mano_vertex_t))) {
        state->failed = true;
        return false;
    }

    *slot = &state->vertices.items[state->vertices.count];
    state->vertices.count++;
    return true;
}

static bool push_index(mano_draw_list_state_t *state, uint32_t value) {
    if (!grow_block((void **)&state->indices.items, &state->indices.capacity,
                    state->indices.count, sizeof(uint32_t))) {
        state->failed = true;
        return false;
    }

    state->indices.items[state->indices.count] = value;
    state->indices.count++;
    return true;
}

static mano_vertex_t make_vertex(float x, float y, float u, float v,
                                 mano_color_t tint) {
    mano_vertex_t result;

    memset(&result, 0, sizeof(result));

    const float alpha = (float)tint.a / 255.0F;

    result.x = x;
    result.y = y;
    result.u = u;
    result.v = v;
    result.rgba[0] = (uint8_t)((float)tint.r * alpha);
    result.rgba[1] = (uint8_t)((float)tint.g * alpha);
    result.rgba[2] = (uint8_t)((float)tint.b * alpha);
    result.rgba[3] = tint.a;
    return result;
}

static mano_vertex_t make_shape_vertex(float x, float y, float u, float v,
                                       mano_color_t tint, mano_rect_t area,
                                       mano_corners_t radius, float stroke) {
    mano_vertex_t result = make_vertex(x, y, u, v, tint);

    result.shape[0] = area.x;
    result.shape[1] = area.y;
    result.shape[2] = mano_rect_right(area);
    result.shape[3] = mano_rect_bottom(area);
    result.radii[0] = radius.top_left;
    result.radii[1] = radius.top_right;
    result.radii[2] = radius.bottom_right;
    result.radii[3] = radius.bottom_left;
    result.stroke = stroke;
    return result;
}

static mano_corners_t clamp_corners(mano_rect_t area, mano_corners_t radius) {
    const float limit = larger(smaller(area.w, area.h) * 0.5F, 0.0F);
    mano_corners_t result;

    result.top_left = clamp_between(radius.top_left, 0.0F, limit);
    result.top_right = clamp_between(radius.top_right, 0.0F, limit);
    result.bottom_right = clamp_between(radius.bottom_right, 0.0F, limit);
    result.bottom_left = clamp_between(radius.bottom_left, 0.0F, limit);
    return result;
}

static bool rounded(mano_corners_t radius) {
    return radius.top_left >= 0.5F || radius.top_right >= 0.5F ||
           radius.bottom_right >= 0.5F || radius.bottom_left >= 0.5F;
}

static mano_uvs_t image_uvs(mano_rect_t area, mano_image_style_t style,
                            float aspect) {
    mano_uvs_t result = {.u0 = 0.0F, .v0 = 0.0F, .u1 = 1.0F, .v1 = 1.0F};

    if (!style.cover || aspect <= 0.0F || area.w <= 0.0F || area.h <= 0.0F) {
        return result;
    }

    const float box_aspect = area.w / area.h;

    if (box_aspect > aspect) {
        result.v0 = (1.0F - (aspect / box_aspect)) * 0.5F;
        result.v1 = 1.0F - result.v0;
    } else if (box_aspect < aspect) {
        result.u0 = (1.0F - (box_aspect / aspect)) * 0.5F;
        result.u1 = 1.0F - result.u0;
    }

    return result;
}

static mano_rect_t union_area(mano_rect_t earlier, mano_rect_t later) {
    if (mano_rect_empty(earlier)) {
        return later;
    }

    if (mano_rect_empty(later)) {
        return earlier;
    }

    const float left = smaller(earlier.x, later.x);
    const float top = smaller(earlier.y, later.y);

    return (mano_rect_t){
        .x = left,
        .y = top,
        .w = larger(mano_rect_right(earlier), mano_rect_right(later)) - left,
        .h = larger(mano_rect_bottom(earlier), mano_rect_bottom(later)) - top,
    };
}

static float u_at(float x, mano_rect_t area, mano_uvs_t uv) {
    const float width = area.w > 0.0F ? area.w : 1.0F;
    return ((x - area.x) / width * (uv.u1 - uv.u0)) + uv.u0;
}

static float v_at(float y, mano_rect_t area, mano_uvs_t uv) {
    const float height = area.h > 0.0F ? area.h : 1.0F;
    return ((y - area.y) / height * (uv.v1 - uv.v0)) + uv.v0;
}

void mano_draw_list_state_init(mano_draw_list_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));

    state->white = MANO_TEXTURE_NONE;

    state->viewport =
        (mano_rect_t){.x = 0.0F, .y = 0.0F, .w = 1280.0F, .h = 720.0F};
}

void mano_draw_list_state_release(mano_draw_list_state_t *state) {
    if (state == NULL) {
        return;
    }

    free(state->vertices.items);
    free(state->indices.items);
    free(state->batches.items);
    free(state->clips.items);
    free(state->parts.items);
    memset(state, 0, sizeof(*state));
}

void mano_draw_list_state_reset(mano_draw_list_state_t *state) {
    if (state == NULL) {
        return;
    }

    state->vertices.count = 0U;
    state->indices.count = 0U;
    state->batches.count = 0U;
    state->clips.count = 0U;
    state->submitted = false;
    state->failed = false;
}

void mano_draw_list_state_begin(mano_draw_list_state_t *state,
                                mano_texture_id_t white) {
    if (state == NULL) {
        return;
    }

    mano_draw_list_state_reset(state);
    state->white = white;
    state->vertical_pan = 0.0F;
}

void mano_draw_list_state_set_viewport(mano_draw_list_state_t *state,
                                       mano_rect_t viewport,
                                       mano_pixel_extent_t pixels) {
    if (state == NULL) {
        return;
    }

    state->viewport = viewport;
    state->pixel_width = pixels.width;
    state->pixel_height = pixels.height;
}

void mano_draw_list_state_set_vertical_pan(mano_draw_list_state_t *state,
                                           float offset) {
    if (state == NULL) {
        return;
    }

    state->vertical_pan = offset > 0.0F ? offset : 0.0F;
}

mano_rect_t
mano_draw_list_state_current_clip(const mano_draw_list_state_t *state) {
    if (state == NULL) {
        return (mano_rect_t){0.0F, 0.0F, 0.0F, 0.0F};
    }

    if (state->clips.count == 0U) {
        return state->viewport;
    }

    return state->clips.items[state->clips.count - 1U];
}

void mano_draw_list_state_push_clip(mano_draw_list_state_t *state,
                                    mano_rect_t area) {
    if (state == NULL) {
        return;
    }

    if (!grow_block((void **)&state->clips.items, &state->clips.capacity,
                    state->clips.count, sizeof(mano_rect_t))) {
        state->failed = true;
        return;
    }

    const mano_rect_t next =
        mano_rect_intersect(mano_draw_list_state_current_clip(state), area);

    state->clips.items[state->clips.count] = next;
    state->clips.count++;
}

void mano_draw_list_state_pop_clip(mano_draw_list_state_t *state) {
    if (state == NULL) {
        return;
    }

    if (state->clips.count > 0U) {
        state->clips.count--;
    }
}

void mano_draw_list_state_record_batch(mano_draw_list_state_t *state,
                                       mano_texture_id_t texture, size_t first,
                                       bool text,
                                       const mano_crossfade_pair_t *blend) {
    if (state == NULL || first > state->indices.count) {
        return;
    }

    const size_t count = state->indices.count - first;

    if (count == 0U) {
        return;
    }

    const mano_rect_t clip_area = mano_draw_list_state_current_clip(state);

    // A cross-fade never merges with another batch: its rectangles and weight
    // ride in the uniform block, so one draw can carry only one pair.
    if (state->batches.count > 0U && blend == NULL) {
        mano_batch_t *last = &state->batches.items[state->batches.count - 1U];

        if (!last->has_blend && last->texture == texture &&
            last->text == text && last->first + last->count == first &&
            last->clip.x == clip_area.x && last->clip.y == clip_area.y &&
            last->clip.w == clip_area.w && last->clip.h == clip_area.h) {
            last->count += count;
            return;
        }
    }

    if (!grow_block((void **)&state->batches.items, &state->batches.capacity,
                    state->batches.count, sizeof(mano_batch_t))) {
        state->failed = true;
        return;
    }

    mano_batch_t *next = &state->batches.items[state->batches.count];

    memset(next, 0, sizeof(*next));
    next->clip = clip_area;
    next->texture = texture;
    next->has_blend = blend != NULL;

    if (blend != NULL) {
        next->blend = *blend;
    }

    next->text = text;
    next->first = first;
    next->count = count;
    state->batches.count++;
}

uint32_t mano_draw_list_state_push_vertex(mano_draw_list_state_t *state,
                                          float x, float y, float u, float v,
                                          mano_color_t tint) {
    mano_vertex_t *slot = NULL;

    if (state == NULL || !push_vertex_slot(state, &slot)) {
        return 0U;
    }

    *slot = make_vertex(x, y, u, v, tint);
    return (uint32_t)(state->vertices.count - 1U);
}

uint32_t mano_draw_list_state_push_shape_vertex(
    mano_draw_list_state_t *state, float x, float y, float u, float v,
    mano_color_t tint, mano_rect_t area, mano_corners_t radius, float stroke) {
    mano_vertex_t *slot = NULL;

    if (state == NULL || !push_vertex_slot(state, &slot)) {
        return 0U;
    }

    *slot = make_shape_vertex(x, y, u, v, tint, area, radius, stroke);
    return (uint32_t)(state->vertices.count - 1U);
}

void mano_draw_list_state_push_triangle(mano_draw_list_state_t *state,
                                        uint32_t a, uint32_t b, uint32_t c) {
    if (state == NULL) {
        return;
    }

    if (!push_index(state, a) || !push_index(state, b) ||
        !push_index(state, c)) {
        return;
    }
}

void mano_draw_list_state_push_quad(mano_draw_list_state_t *state,
                                    mano_rect_t area, mano_color_t tint,
                                    mano_texture_id_t texture, mano_uvs_t uv,
                                    bool text) {
    if (state == NULL) {
        return;
    }

    const size_t first = state->indices.count;

    const uint32_t a = mano_draw_list_state_push_vertex(state, area.x, area.y,
                                                        uv.u0, uv.v0, tint);

    const uint32_t b = mano_draw_list_state_push_vertex(
        state, mano_rect_right(area), area.y, uv.u1, uv.v0, tint);

    const uint32_t c = mano_draw_list_state_push_vertex(
        state, mano_rect_right(area), mano_rect_bottom(area), uv.u1, uv.v1,
        tint);

    const uint32_t d = mano_draw_list_state_push_vertex(
        state, area.x, mano_rect_bottom(area), uv.u0, uv.v1, tint);

    mano_draw_list_state_push_triangle(state, a, b, c);
    mano_draw_list_state_push_triangle(state, a, c, d);
    mano_draw_list_state_record_batch(state, texture, first, text, NULL);
}

void mano_draw_list_state_blend_quad(mano_draw_list_state_t *state,
                                     mano_crossfade_pair_t pair,
                                     mano_color_t tint) {
    if (state == NULL) {
        return;
    }

    const mano_rect_t area = union_area(pair.previous_area, pair.current_area);

    const size_t first = state->indices.count;

    const uint32_t a = mano_draw_list_state_push_vertex(state, area.x, area.y,
                                                        0.0F, 0.0F, tint);

    const uint32_t b = mano_draw_list_state_push_vertex(
        state, mano_rect_right(area), area.y, 0.0F, 0.0F, tint);

    const uint32_t c = mano_draw_list_state_push_vertex(
        state, mano_rect_right(area), mano_rect_bottom(area), 0.0F, 0.0F, tint);

    const uint32_t d = mano_draw_list_state_push_vertex(
        state, area.x, mano_rect_bottom(area), 0.0F, 0.0F, tint);

    mano_draw_list_state_push_triangle(state, a, b, c);
    mano_draw_list_state_push_triangle(state, a, c, d);
    mano_draw_list_state_record_batch(state, pair.current, first, false, &pair);
}

void mano_draw_list_state_shape_quad(mano_draw_list_state_t *state,
                                     mano_rect_t area, mano_color_t top,
                                     mano_color_t bottom, mano_corners_t radius,
                                     mano_texture_id_t texture, mano_uvs_t uv,
                                     float stroke) {
    if (state == NULL) {
        return;
    }

    const mano_corners_t clamped = clamp_corners(area, radius);

    const mano_rect_t box = {
        .x = area.x - SHAPE_MARGIN,
        .y = area.y - SHAPE_MARGIN,
        .w = area.w + (SHAPE_MARGIN * 2.0F),
        .h = area.h + (SHAPE_MARGIN * 2.0F),
    };

    const float right = mano_rect_right(box);
    const float under = mano_rect_bottom(box);

    const size_t first = state->indices.count;

    const uint32_t a = mano_draw_list_state_push_shape_vertex(
        state, box.x, box.y, u_at(box.x, area, uv), v_at(box.y, area, uv), top,
        area, clamped, stroke);

    const uint32_t b = mano_draw_list_state_push_shape_vertex(
        state, right, box.y, u_at(right, area, uv), v_at(box.y, area, uv), top,
        area, clamped, stroke);

    const uint32_t c = mano_draw_list_state_push_shape_vertex(
        state, right, under, u_at(right, area, uv), v_at(under, area, uv),
        bottom, area, clamped, stroke);

    const uint32_t d = mano_draw_list_state_push_shape_vertex(
        state, box.x, under, u_at(box.x, area, uv), v_at(under, area, uv),
        bottom, area, clamped, stroke);

    mano_draw_list_state_push_triangle(state, a, b, c);
    mano_draw_list_state_push_triangle(state, a, c, d);
    mano_draw_list_state_record_batch(state, texture, first, false, NULL);
}

void mano_draw_list_state_fill_rounded(mano_draw_list_state_t *state,
                                       mano_rect_t area, mano_color_t tint,
                                       mano_corners_t radius) {
    if (state == NULL || mano_rect_empty(area) || tint.a == 0U) {
        return;
    }

    mano_draw_list_state_shape_quad(state, area, tint, tint, radius,
                                    state->white, MANO_DEFAULT_UV, 0.0F);
}

void mano_draw_list_state_fill_gradient(mano_draw_list_state_t *state,
                                        mano_rect_t area, mano_color_t top,
                                        mano_color_t bottom,
                                        mano_corners_t radius) {
    if (state == NULL || mano_rect_empty(area) ||
        (top.a == 0U && bottom.a == 0U)) {
        return;
    }

    mano_draw_list_state_shape_quad(state, area, top, bottom, radius,
                                    state->white, MANO_DEFAULT_UV, 0.0F);
}

void mano_draw_list_state_stroke(mano_draw_list_state_t *state,
                                 mano_rect_t area, mano_color_t tint,
                                 mano_corners_t radius, float thickness) {
    if (state == NULL || mano_rect_empty(area) || tint.a == 0U ||
        thickness <= 0.0F) {
        return;
    }

    mano_draw_list_state_shape_quad(state, area, tint, tint, radius,
                                    state->white, MANO_DEFAULT_UV, thickness);
}

void mano_draw_list_state_image(mano_draw_list_state_t *state,
                                mano_texture_id_t texture, mano_rect_t area,
                                mano_image_style_t style, float aspect) {
    if (state == NULL || mano_rect_empty(area) || style.tint.a == 0U ||
        texture == MANO_TEXTURE_NONE) {
        return;
    }

    const mano_uvs_t uv = image_uvs(area, style, aspect);

    if (!rounded(style.radius)) {
        mano_draw_list_state_push_quad(state, area, style.tint, texture, uv,
                                       false);

        return;
    }

    mano_draw_list_state_shape_quad(state, area, style.tint, style.tint,
                                    style.radius, texture, uv, 0.0F);
}

void mano_draw_list_state_crossfade(mano_draw_list_state_t *state,
                                    mano_image_face_t previous,
                                    mano_image_face_t current,
                                    mano_image_style_t style, float t) {
    if (state == NULL || style.tint.a == 0U) {
        return;
    }

    const bool has_previous = previous.texture != MANO_TEXTURE_NONE &&
                              !mano_rect_empty(previous.area);

    const bool has_current =
        current.texture != MANO_TEXTURE_NONE && !mano_rect_empty(current.area);

    // A side that never reached VRAM contributes nothing to a per-pixel blend,
    // which would leave a hole shaped exactly like it, so the image that is
    // ready is painted alone; the same holds at either end of the blend, where
    // one side already owns every pixel and the other would only feather its
    // edge.
    if (!has_previous || !has_current || t <= 0.0F || t >= 1.0F) {
        const bool take_current = has_current && (!has_previous || t >= 1.0F);
        const mano_image_face_t ready = take_current ? current : previous;

        if (ready.texture != MANO_TEXTURE_NONE &&
            !mano_rect_empty(ready.area)) {
            mano_draw_list_state_image(state, ready.texture, ready.area, style,
                                       ready.aspect);
        }

        return;
    }

    const mano_crossfade_pair_t pair = {
        .previous = previous.texture,
        .current = current.texture,
        .previous_area = previous.area,
        .current_area = current.area,
        .previous_uv = image_uvs(previous.area, style, previous.aspect),
        .current_uv = image_uvs(current.area, style, current.aspect),
        .mix = t,
    };

    mano_draw_list_state_blend_quad(state, pair, style.tint);
}

void mano_draw_list_state_glyph(mano_draw_list_state_t *state,
                                mano_texture_id_t texture, mano_rect_t area,
                                float u0, float v0, float u1, float v1,
                                mano_color_t tint) {
    if (state == NULL || mano_rect_empty(area) || tint.a == 0U ||
        texture == MANO_TEXTURE_NONE) {
        return;
    }

    mano_draw_list_state_push_quad(
        state, area, tint, texture,
        (mano_uvs_t){.u0 = u0, .v0 = v0, .u1 = u1, .v1 = v1}, true);
}

bool mano_draw_list_state_empty(const mano_draw_list_state_t *state) {
    return state == NULL || state->batches.count == 0U;
}

struct mano_draw_list {
    mano_draw_list_state_t state;
};

mano_draw_list_t *mano_draw_list_create(void) {
    mano_draw_list_t *list = malloc(sizeof(*list));

    if (list == NULL) {
        return NULL;
    }

    mano_draw_list_state_init(&list->state);
    return list;
}

void mano_draw_list_destroy(mano_draw_list_t *list) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_release(&list->state);
    free(list);
}

void mano_draw_list_begin(mano_draw_list_t *list, mano_texture_id_t white) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_begin(&list->state, white);
}

void mano_draw_list_set_viewport(mano_draw_list_t *list, mano_rect_t viewport,
                                 mano_pixel_extent_t pixels) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_set_viewport(&list->state, viewport, pixels);
}

void mano_draw_list_set_vertical_pan(mano_draw_list_t *list, float offset) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_set_vertical_pan(&list->state, offset);
}

mano_rect_t mano_draw_list_clip(const mano_draw_list_t *list) {
    if (list == NULL) {
        return (mano_rect_t){0.0F, 0.0F, 0.0F, 0.0F};
    }

    return mano_draw_list_state_current_clip(&list->state);
}

void mano_draw_list_push_clip(mano_draw_list_t *list, mano_rect_t area) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_push_clip(&list->state, area);
}

void mano_draw_list_pop_clip(mano_draw_list_t *list) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_pop_clip(&list->state);
}

void mano_draw_list_fill(mano_draw_list_t *list, mano_rect_t area,
                         mano_color_t tint) {
    if (list == NULL || mano_rect_empty(area) || tint.a == 0U) {
        return;
    }

    mano_draw_list_state_push_quad(&list->state, area, tint, list->state.white,
                                   MANO_DEFAULT_UV, false);
}

void mano_draw_list_fill_rounded(mano_draw_list_t *list, mano_rect_t area,
                                 mano_color_t tint, mano_corners_t radius) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_fill_rounded(&list->state, area, tint, radius);
}

void mano_draw_list_fill_gradient(mano_draw_list_t *list, mano_rect_t area,
                                  mano_color_t top, mano_color_t bottom,
                                  mano_corners_t radius) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_fill_gradient(&list->state, area, top, bottom, radius);
}

void mano_draw_list_stroke(mano_draw_list_t *list, mano_rect_t area,
                           mano_color_t tint, mano_corners_t radius,
                           float thickness) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_stroke(&list->state, area, tint, radius, thickness);
}

void mano_draw_list_image(mano_draw_list_t *list, mano_texture_id_t texture,
                          mano_rect_t area, mano_image_style_t style,
                          float aspect) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_image(&list->state, texture, area, style, aspect);
}

void mano_draw_list_crossfade(mano_draw_list_t *list,
                              mano_image_face_t previous,
                              mano_image_face_t current,
                              mano_image_style_t style, float t) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_crossfade(&list->state, previous, current, style, t);
}

void mano_draw_list_glyph(mano_draw_list_t *list, mano_texture_id_t texture,
                          mano_rect_t area, float u0, float v0, float u1,
                          float v1, mano_color_t tint) {
    if (list == NULL) {
        return;
    }

    mano_draw_list_state_glyph(&list->state, texture, area, u0, v0, u1, v1,
                               tint);
}

bool mano_draw_list_empty(const mano_draw_list_t *list) {
    return list == NULL || mano_draw_list_state_empty(&list->state);
}

void mano_draw_list_submit(mano_draw_list_t *list, mano_renderer_t *gpu,
                           float scale) {
    if (list == NULL || gpu == NULL) {
        return;
    }

    mano_draw_list_state_t *state = &list->state;

    // The recorded dp vertices are converted in place, so drawing the same
    // frame twice would scale and pan them twice.
    if (state->submitted) {
        return;
    }

    state->submitted = true;

    if (state->failed || state->batches.count == 0U ||
        state->pixel_width <= 0 || state->pixel_height <= 0) {
        return;
    }

    const float pan = state->vertical_pan;

    mano_draw_list_state_scale_recorded_vertices(state, scale, pan);

    mano_renderer_draw_ui_pipeline(
        gpu, MANO_PIPELINE_UI,
        (mano_pixel_size_t){.width = state->pixel_width,
                            .height = state->pixel_height});

    state->batch_index = 0U;
    state->cursor = state->batches.items[0].first;

    while (state->batch_index < state->batches.count) {
        mano_draw_list_state_gather_chunk(state);

        if (state->parts.count == 0U) {
            break;
        }

        if (!mano_draw_list_state_upload_chunk(state, gpu)) {
            return;
        }

        mano_draw_list_state_draw_chunk_parts(state, gpu, scale, pan);
    }
}
