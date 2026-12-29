#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list_state.h"
#include "manotete/engine/ui/draw_list_types.h"

// One chunk stays inside the 16-bit index range a single draw can address,
// which is also what every backend's index buffer is sized for.
static const size_t VERTEX_CHUNK_LIMIT = 16384U;

// Two triangles per quad, so a chunk of quads fills exactly this many indices.
static const size_t INDEX_CHUNK_LIMIT = (VERTEX_CHUNK_LIMIT / 2U) * 3U;

static float clamp_between(float value, float low, float high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

// The parts list is cleared on every gather, so its capacity has to grow here
// instead of inside a push helper the other file keeps private.
static bool push_part(mano_draw_list_state_t *state, mano_chunk_part_t part) {
    if (state->parts.count == state->parts.capacity) {
        const size_t next =
            state->parts.capacity == 0U ? 64U : state->parts.capacity * 2U;

        mano_chunk_part_t *grown =
            realloc(state->parts.items, next * sizeof(*grown));

        if (grown == NULL) {
            state->failed = true;
            return false;
        }

        state->parts.items = grown;
        state->parts.capacity = next;
    }

    state->parts.items[state->parts.count] = part;
    state->parts.count++;
    return true;
}

static void crossfade_params(const mano_crossfade_pair_t *pair, float scale,
                             float pan, float *out) {
    out[0] = pair->previous_area.x * scale;
    out[1] = (pair->previous_area.y - pan) * scale;
    out[2] = pair->previous_area.w * scale;
    out[3] = pair->previous_area.h * scale;
    out[4] = pair->current_area.x * scale;
    out[5] = (pair->current_area.y - pan) * scale;
    out[6] = pair->current_area.w * scale;
    out[7] = pair->current_area.h * scale;
    out[8] = pair->previous_uv.u0;
    out[9] = pair->previous_uv.v0;
    out[10] = pair->previous_uv.u1;
    out[11] = pair->previous_uv.v1;
    out[12] = pair->current_uv.u0;
    out[13] = pair->current_uv.v0;
    out[14] = pair->current_uv.u1;
    out[15] = pair->current_uv.v1;
    out[16] = 1.0F;
    out[17] = pair->mix;
    out[18] = 0.0F;
    out[19] = 0.0F;
}

void mano_draw_list_state_scale_recorded_vertices(mano_draw_list_state_t *state,
                                                  float scale, float pan) {
    if (state == NULL) {
        return;
    }

    for (size_t index = 0U; index < state->vertices.count; ++index) {
        mano_vertex_t *target = &state->vertices.items[index];

        target->x *= scale;
        target->y = (target->y - pan) * scale;
        target->shape[0] *= scale;
        target->shape[1] = (target->shape[1] - pan) * scale;
        target->shape[2] *= scale;
        target->shape[3] = (target->shape[3] - pan) * scale;

        for (size_t corner = 0U; corner < 4U; ++corner) {
            target->radii[corner] *= scale;
        }

        target->stroke *= scale;
    }
}

void mano_draw_list_state_gather_chunk(mano_draw_list_state_t *state) {
    if (state == NULL) {
        return;
    }

    state->first_vertex = (size_t)-1;
    state->last_vertex = 0U;
    state->index_total = 0U;
    state->parts.count = 0U;

    while (state->batch_index < state->batches.count &&
           state->index_total < INDEX_CHUNK_LIMIT) {
        const mano_batch_t *current = &state->batches.items[state->batch_index];

        const size_t end = current->first + current->count;
        const size_t begin = state->cursor;
        size_t stop = begin;

        // Indices are added in whole triangles, so a chunk may end in the
        // middle of a batch without tearing one apart.
        while (stop < end) {
            const size_t next = end < stop + 3U ? end : stop + 3U;

            if (state->index_total + (next - stop) > INDEX_CHUNK_LIMIT) {
                break;
            }

            size_t low = (size_t)-1;
            size_t high = 0U;

            for (size_t item = stop; item < next; ++item) {
                const size_t used = state->indices.items[item];
                low = used < low ? used : low;
                high = used > high ? used : high;
            }

            const size_t span_first =
                state->first_vertex < low ? state->first_vertex : low;

            const size_t span_last =
                state->last_vertex > high + 1U ? state->last_vertex : high + 1U;

            if (state->index_total > 0U &&
                span_last - span_first > VERTEX_CHUNK_LIMIT) {
                break;
            }

            state->first_vertex = span_first;
            state->last_vertex = span_last;
            state->index_total += next - stop;
            stop = next;
        }

        if (stop > begin) {
            const mano_chunk_part_t part = {
                .batch = state->batch_index,
                .first = begin,
                .count = stop - begin,
            };

            if (!push_part(state, part)) {
                break;
            }
        }

        state->cursor = stop;

        if (stop < end) {
            break;
        }

        state->batch_index++;

        if (state->batch_index < state->batches.count) {
            state->cursor = state->batches.items[state->batch_index].first;
        }
    }
}

bool mano_draw_list_state_upload_chunk(mano_draw_list_state_t *state,
                                       mano_renderer_t *gpu) {
    if (state == NULL || gpu == NULL || state->parts.count == 0U) {
        return false;
    }

    const size_t vertex_count = state->last_vertex - state->first_vertex;

    // Every part of the chunk sits on one contiguous run of `indices`, so the
    // rebasing can happen in place; those entries are never read as absolute
    // values again, and later chunks own the untouched tail.
    const size_t first = state->parts.items[0].first;
    const size_t chunk_index_total = state->index_total;
    const size_t chunk_first_vertex = state->first_vertex;

    for (size_t offset = 0U; offset < chunk_index_total; ++offset) {
        uint32_t *entry = &state->indices.items[first + offset];
        *entry = (uint32_t)((size_t)*entry - chunk_first_vertex);
    }

    return mano_renderer_draw_ui_upload(
        gpu, &state->vertices.items[state->first_vertex],
        vertex_count * sizeof(mano_vertex_t), &state->indices.items[first],
        chunk_index_total * sizeof(uint32_t));
}

void mano_draw_list_state_draw_chunk_parts(const mano_draw_list_state_t *state,
                                           mano_renderer_t *gpu, float scale,
                                           float pan) {
    if (state == NULL || gpu == NULL) {
        return;
    }

    size_t offset = 0U;

    const float pixel_width = (float)state->pixel_width;
    const float pixel_height = (float)state->pixel_height;

    for (size_t part_index = 0U; part_index < state->parts.count;
         ++part_index) {
        const mano_chunk_part_t *part = &state->parts.items[part_index];

        const mano_batch_t *current = &state->batches.items[part->batch];

        const float left =
            clamp_between(floorf(current->clip.x * scale), 0.0F, pixel_width);

        const float right = clamp_between(
            ceilf(mano_rect_right(current->clip) * scale), 0.0F, pixel_width);

        const float top = clamp_between(floorf((current->clip.y - pan) * scale),
                                        0.0F, pixel_height);

        const float bottom = clamp_between(
            ceilf((mano_rect_bottom(current->clip) - pan) * scale), 0.0F,
            pixel_height);

        // A pan can push a batch completely outside the window, where a scissor
        // rectangle with negative size is invalid on the backends.
        if (right > left && bottom > top) {
            const float clip[4] = {left, top, right - left, bottom - top};

            mano_renderer_draw_ui_text_mode(gpu, current->text);

            mano_renderer_draw_ui_clip(gpu, clip, 4U);

            // Every batch states what it blends, so a plain batch after a
            // cross-fade cannot inherit its rectangles or its weight.
            if (current->has_blend) {
                float params[MANO_CROSSFADE_PARAM_COUNT];

                crossfade_params(&current->blend, scale, pan, params);

                mano_renderer_draw_ui_crossfade(gpu, current->blend.previous,
                                                params,
                                                MANO_CROSSFADE_PARAM_COUNT);
            } else {
                mano_renderer_draw_ui_crossfade(gpu, MANO_TEXTURE_NONE, NULL,
                                                0U);
            }

            if (current->texture != MANO_TEXTURE_NONE) {
                mano_renderer_draw_ui_texture(gpu, current->texture);
            }

            mano_renderer_draw_ui_triangles(gpu, offset, (uint32_t)part->count);
        }

        offset += part->count;
    }
}
