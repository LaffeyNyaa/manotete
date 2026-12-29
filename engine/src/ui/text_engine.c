#include "manotete/engine/ui/text_engine.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_atlas.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_rasterizer.h"

static const float LINE_BAND_SLACK = 2.0F;

struct mano_text_engine {
    mano_text_engine_state_t state;
};

static float max_float(float a, float b) { return a > b ? a : b; }

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

static void paint_line(mano_draw_list_t *out, mano_text_engine_state_t *state,
                       mano_font_face_t face, float size, mano_rect_t box,
                       const mano_text_style_t *style, bool revealing,
                       mano_rect_t clip_area, const mano_text_row_t *line,
                       float line_width, size_t *revealed, float baseline) {
    float pen_x = box.x;

    if (style->align == MANO_TEXT_ALIGN_CENTER) {
        pen_x = box.x + ((box.w - line_width) * 0.5F);
    } else if (style->align == MANO_TEXT_ALIGN_RIGHT) {
        pen_x = mano_rect_right(box) - line_width;
    }

    size_t cursor = 0U;

    while (cursor < line->size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(line->text, line->size, cursor);

        const mano_text_glyph_t *glyph =
            mano_text_engine_state_bake_glyph(state, face, decoded.code);

        const float reveal_alpha =
            revealing ? clamp_unit(style->reveal - (float)*revealed) : 1.0F;

        if (glyph != NULL && decoded.code != 0x20U && reveal_alpha > 0.0F &&
            glyph->visible) {
            const mano_rect_t target = {
                .x = pen_x + (glyph->bearing_x * size),
                .y = baseline - (glyph->bearing_y * size),
                .w = glyph->width * size,
                .h = glyph->height * size,
            };

            if (!mano_rect_empty(mano_rect_intersect(target, clip_area))) {
                mano_draw_list_glyph(
                    out, mano_text_atlas_texture(state->atlas, glyph->page),
                    target, glyph->u0, glyph->v0, glyph->u1, glyph->v1,
                    mano_color_scaled_alpha(style->tint, reveal_alpha));
            }
        }

        *revealed += 1U;
        pen_x += (glyph != NULL ? glyph->advance : 0.5F) * size;
        cursor += decoded.length;
    }
}

mano_text_engine_t *mano_text_engine_create(mano_renderer_t *target) {
    mano_text_engine_t *engine =
        (mano_text_engine_t *)calloc(1U, sizeof(mano_text_engine_t));

    if (engine == NULL) {
        return NULL;
    }

    if (mano_text_engine_state_create(target, &engine->state) != MANO_OK) {
        free(engine);
        return NULL;
    }

    return engine;
}

void mano_text_engine_destroy(mano_text_engine_t *engine) {
    if (engine == NULL) {
        return;
    }

    mano_text_engine_state_release(&engine->state);
    free(engine);
}

void mano_text_engine_set_scale(mano_text_engine_t *engine,
                                float pixels_per_dp) {
    if (engine != NULL && pixels_per_dp > 0.0F) {
        engine->state.scale = pixels_per_dp;
    }
}

float mano_text_engine_scale(const mano_text_engine_t *engine) {
    return engine != NULL ? engine->state.scale : 1.0F;
}

float mano_text_engine_line_height(const mano_text_engine_t *engine,
                                   const mano_text_style_t *style) {
    if (engine == NULL || style == NULL) {
        return 0.0F;
    }

    if (style->line_height > 0.0F) {
        return style->line_height;
    }

    return mano_text_engine_state_natural_line_height(
        (mano_text_engine_state_t *)&engine->state, style->face,
        (float)style->size);
}

float mano_text_engine_measure(mano_text_engine_t *engine, const char *text,
                               size_t size, const mano_text_style_t *style) {
    if (engine == NULL || style == NULL) {
        return 0.0F;
    }

    const mano_text_layout_t *built = mano_text_engine_state_get_layout(
        &engine->state, text, size, style, 0.0F, false, false);

    const float width = built != NULL ? built->width : 0.0F;

    if (built != NULL) {
        mano_text_engine_state_release_layout(&engine->state, built);
    }

    return width;
}

float mano_text_engine_measure_height(mano_text_engine_t *engine,
                                      const char *text, size_t size,
                                      const mano_text_style_t *style,
                                      float width) {
    if (engine == NULL || style == NULL) {
        return 0.0F;
    }

    const mano_text_layout_t *built = mano_text_engine_state_get_layout(
        &engine->state, text, size, style, width, style->wrap, false);

    const float height = built != NULL ? built->height : 0.0F;

    if (built != NULL) {
        mano_text_engine_state_release_layout(&engine->state, built);
    }

    return height;
}

const mano_text_layout_t *
mano_text_engine_layout(mano_text_engine_t *engine, const char *text,
                        size_t size, const mano_text_style_t *style,
                        float width) {
    if (engine == NULL || style == NULL) {
        return NULL;
    }

    return mano_text_engine_state_get_layout(
        &engine->state, text, size, style, width, style->wrap, style->ellipsis);
}

void mano_text_engine_release_layout(mano_text_engine_t *engine,
                                     const mano_text_layout_t *layout) {
    if (engine != NULL) {
        mano_text_engine_state_release_layout(&engine->state, layout);
    }
}

float mano_text_engine_draw(mano_text_engine_t *engine, mano_draw_list_t *out,
                            const char *text, size_t size, mano_rect_t box,
                            const mano_text_style_t *style) {
    if (engine == NULL || out == NULL || style == NULL) {
        return 0.0F;
    }

    mano_text_engine_state_t *state = &engine->state;

    const mano_text_layout_t *built = mano_text_engine_state_get_layout(
        state, text, size, style, box.w, style->wrap, style->ellipsis);

    if (built == NULL) {
        return 0.0F;
    }

    const float block_height = built->height;

    const mano_font_face_t face =
        mano_text_rasterizer_canonical_face(state->rasterizer, style->face);

    const float font_size = (float)style->size;

    const float line_height = style->line_height > 0.0F
                                  ? style->line_height
                                  : mano_text_engine_state_natural_line_height(
                                        state, face, font_size);

    float pen_y = box.y + (style->center_vertical
                               ? max_float(0.0F, (box.h - block_height) * 0.5F)
                               : 0.0F);

    const float ascent =
        mano_text_rasterizer_ascent_em(state->rasterizer, face) * font_size;

    const float descent =
        mano_text_rasterizer_descent_em(state->rasterizer, face) * font_size;

    const float line_ascent =
        max_float(0.0F, (line_height - ascent - descent) * 0.5F) + ascent;

    const float line_span = max_float(line_height, ascent + descent);
    const float line_step = line_height + style->line_gap;
    const float band_slack = font_size * LINE_BAND_SLACK;
    const mano_rect_t clip_area = mano_draw_list_clip(out);
    const bool revealing = style->reveal >= 0.0F;
    size_t revealed = 0U;

    for (size_t index = 0U; index < built->count; ++index) {
        const mano_text_row_t *line = &built->items[index];

        revealed = line->start;

        const float band_top = pen_y - band_slack;
        const float band_bottom = pen_y + line_span + band_slack;
        const bool above = band_bottom <= clip_area.y;
        const bool below = band_top >= mano_rect_bottom(clip_area);

        if (above || below) {
            // Lines advance downward, so the first one past the bottom ends
            // the run; a negative step would break that ordering.
            if (below && line_step > 0.0F) {
                break;
            }

            pen_y += line_step;
            continue;
        }

        const float baseline = pen_y + line_ascent;

        paint_line(out, state, face, font_size, box, style, revealing,
                   clip_area, line, line->width, &revealed, baseline);

        pen_y += line_step;
    }

    mano_text_engine_state_release_layout(state, built);
    return block_height;
}

mano_status_t mano_text_engine_elide(mano_text_engine_t *engine,
                                     const char *text, size_t size,
                                     const mano_text_style_t *style,
                                     float width, mano_text_elide_side_t side,
                                     char **out) {
    if (engine == NULL || style == NULL || out == NULL ||
        (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const char *run = text != NULL ? text : "";

    if (side == MANO_TEXT_ELIDE_START) {
        mano_text_style_t adjusted = *style;
        adjusted.wrap = false;
        adjusted.ellipsis = false;

        if (mano_text_engine_measure(engine, run, size, &adjusted) <= width ||
            size == 0U) {
            char *copy = (char *)malloc(size + 1U);

            if (copy == NULL) {
                return MANO_ERR_ALLOC;
            }

            memcpy(copy, run, size);
            copy[size] = '\0';
            *out = copy;
            return MANO_OK;
        }

        const mano_font_face_t face = mano_text_rasterizer_canonical_face(
            engine->state.rasterizer, adjusted.face);

        const float font_size = (float)adjusted.size;

        const float ellipsis_width = mano_text_engine_state_advance_of(
            &engine->state, face, MANO_TEXT_ELLIPSIS_CODEPOINT, font_size);

        float visible = 0.0F;
        size_t begin = size;

        while (begin > 0U) {
            const size_t previous = mano_utf8_previous(run, size, begin);

            const mano_utf8_codepoint_t decoded =
                mano_utf8_decode(run, size, previous);

            const float advance = mano_text_engine_state_advance_of(
                &engine->state, face, decoded.code, font_size);

            if (visible + advance + ellipsis_width > width) {
                break;
            }

            visible += advance;
            begin = previous;
        }

        const size_t ellipsis_size = sizeof(MANO_TEXT_ELLIPSIS) - 1U;
        const size_t tail_size = size - begin;
        char *elided = (char *)malloc(ellipsis_size + tail_size + 1U);

        if (elided == NULL) {
            return MANO_ERR_ALLOC;
        }

        memcpy(elided, MANO_TEXT_ELLIPSIS, ellipsis_size);
        memcpy(elided + ellipsis_size, run + begin, tail_size);
        elided[ellipsis_size + tail_size] = '\0';
        *out = elided;

        return MANO_OK;
    }

    mano_text_style_t adjusted = *style;
    adjusted.wrap = false;
    adjusted.ellipsis = true;

    const mano_text_layout_t *built = mano_text_engine_state_get_layout(
        &engine->state, run, size, &adjusted, width, false, true);

    if (built == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t total = built->count > 0U ? built->count - 1U : 0U;

    for (size_t index = 0U; index < built->count; ++index) {
        total += built->items[index].size;
    }

    char *elided = (char *)malloc(total + 1U);

    if (elided == NULL) {
        mano_text_engine_state_release_layout(&engine->state, built);
        return MANO_ERR_ALLOC;
    }

    size_t at = 0U;

    for (size_t index = 0U; index < built->count; ++index) {
        if (index > 0U) {
            elided[at++] = '\n';
        }

        memcpy(elided + at, built->items[index].text, built->items[index].size);
        at += built->items[index].size;
    }

    elided[at] = '\0';
    mano_text_engine_state_release_layout(&engine->state, built);
    *out = elided;

    return MANO_OK;
}

float mano_text_engine_caret_offset(mano_text_engine_t *engine,
                                    const char *text, size_t size,
                                    const mano_text_style_t *style,
                                    size_t byte_offset) {
    if (engine == NULL || style == NULL || text == NULL) {
        return 0.0F;
    }

    const mano_font_face_t face = mano_text_rasterizer_canonical_face(
        engine->state.rasterizer, style->face);

    const float font_size = (float)style->size;
    float position = 0.0F;
    size_t cursor = 0U;

    while (cursor < size && cursor < byte_offset) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(text, size, cursor);

        position += mano_text_engine_state_advance_of(&engine->state, face,
                                                      decoded.code, font_size);

        cursor += decoded.length;
    }

    return position;
}

size_t mano_text_engine_caret_index(mano_text_engine_t *engine,
                                    const char *text, size_t size,
                                    const mano_text_style_t *style,
                                    float offset) {
    if (engine == NULL || style == NULL || text == NULL) {
        return 0U;
    }

    const mano_font_face_t face = mano_text_rasterizer_canonical_face(
        engine->state.rasterizer, style->face);

    const float font_size = (float)style->size;
    float position = 0.0F;
    size_t cursor = 0U;

    while (cursor < size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(text, size, cursor);

        const float advance = mano_text_engine_state_advance_of(
            &engine->state, face, decoded.code, font_size);

        if (offset < position + (advance * 0.5F)) {
            return cursor;
        }

        position += advance;
        cursor += decoded.length;
    }

    return size;
}

void mano_text_engine_clear(mano_text_engine_t *engine) {
    if (engine != NULL) {
        mano_text_engine_state_clear_layouts(&engine->state);
    }
}

void mano_text_engine_prebake_now(mano_text_engine_t *engine,
                                  const uint32_t *points, size_t count) {
    if (engine == NULL || points == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        const uint32_t codepoint = points[index];

        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (size_t role = 0U; role < 2U; ++role) {
            const mano_font_face_t wanted = (mano_font_face_t)role;

            const mano_font_face_t face = mano_text_rasterizer_canonical_face(
                engine->state.rasterizer, wanted);

            if (face != wanted) {
                continue;
            }

            (void)mano_text_engine_state_bake_glyph_now(&engine->state, face,
                                                        codepoint);
        }
    }
}

void mano_text_engine_begin_prebake(mano_text_engine_t *engine,
                                    const uint32_t *points, size_t count) {
    if (engine == NULL) {
        return;
    }

    uint32_t *copy = NULL;

    if (count != 0U) {
        copy = (uint32_t *)malloc(count * sizeof(uint32_t));

        if (copy == NULL) {
            return;
        }

        memcpy(copy, points, count * sizeof(uint32_t));
    }

    free(engine->state.prebake_codepoints);
    engine->state.prebake_codepoints = copy;
    engine->state.prebake_codepoint_count = count;
    mano_text_engine_state_queue_prebake(&engine->state, copy, count);
}

float mano_text_engine_prebake_progress(const mano_text_engine_t *engine) {
    if (engine == NULL || engine->state.prebake_total == 0U) {
        return 1.0F;
    }

    return (float)engine->state.prebake_done /
           (float)engine->state.prebake_total;
}

bool mano_text_engine_prebake_pending(const mano_text_engine_t *engine) {
    return engine != NULL &&
           engine->state.prebake_done < engine->state.prebake_total;
}

bool mano_text_engine_prebake_cached(const mano_text_engine_t *engine) {
    return engine != NULL &&
           mano_font_bake_cache_ready(engine->state.bake_cache);
}

void mano_text_engine_advance_prebake(mano_text_engine_t *engine,
                                      uint64_t budget_microseconds) {
    if (engine != NULL) {
        mano_text_engine_state_drain_glyphs(&engine->state,
                                            budget_microseconds);
    }
}

void mano_text_engine_begin_frame(mano_text_engine_t *engine) {
    if (engine == NULL) {
        return;
    }

    mano_text_engine_state_rebuild_atlas(&engine->state);

    mano_text_engine_state_drain_glyphs(&engine->state,
                                        MANO_GLYPH_PACK_BUDGET_MICROSECONDS);
}
