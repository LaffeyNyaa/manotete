#include "manotete/engine/ui/text_layout_builder.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/text_unicode.h"

typedef struct mano_layout_unit {
    size_t offset;
    size_t length;
    float advance;
    mano_layout_unit_kind_t kind;
} mano_layout_unit_t;

typedef struct mano_layout_builder {
    mano_text_engine_state_t *state;
    const mano_text_style_t *style;
    const char *text;
    size_t size;
    mano_text_layout_t *out;
    mano_font_face_t face;
    float font_size;
    float limit;
    bool wrap;
    bool ellipsis;
    size_t cursor;
    size_t consumed;
    size_t line_begin;
    size_t line_start;
    float line_width;
    float break_width;
    size_t last_break;
} mano_layout_builder_t;

uint64_t mano_text_layout_key(const char *text, size_t size,
                              const int32_t *fields, size_t field_count) {
    const uint64_t hash =
        mano_hash_fnv1a_string(text != NULL ? text : "", size);

    return mano_hash_fnv1a_bytes(fields, field_count * sizeof(int32_t), hash);
}

void mano_text_layout_evict(mano_text_engine_state_t *state) {
    if (state == NULL || state->layouts == NULL) {
        return;
    }

    size_t victim = MANO_TEXT_MAX_CACHE_ENTRIES;
    uint64_t oldest = UINT64_MAX;

    for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
        const mano_layout_cache_entry_t *entry = state->layouts[index];

        if (entry != NULL && entry->borrow == 0U && entry->used < oldest) {
            oldest = entry->used;
            victim = index;
        }
    }

    if (victim < MANO_TEXT_MAX_CACHE_ENTRIES) {
        mano_text_layout_release(&state->layouts[victim]->layout);
        free(state->layouts[victim]);
        state->layouts[victim] = NULL;
    }
}

mano_layout_unit_kind_t mano_layout_unit_kind_of(uint32_t codepoint) {
    if (codepoint == 0x20U) {
        return MANO_LAYOUT_UNIT_SPACE;
    }

    if (mano_text_is_wide(codepoint)) {
        return MANO_LAYOUT_UNIT_WIDE;
    }

    return MANO_LAYOUT_UNIT_NARROW;
}

static void builder_emit_line(mano_layout_builder_t *builder, size_t end,
                              float emitted) {
    if (end > builder->size) {
        end = builder->size;
    }

    if (end < builder->line_begin) {
        end = builder->line_begin;
    }

    (void)mano_text_layout_add_row(
        builder->out, builder->text + builder->line_begin,
        end - builder->line_begin, builder->line_start, emitted);

    if (emitted > builder->out->width) {
        builder->out->width = emitted;
    }
}

static void builder_break_line(mano_layout_builder_t *builder) {
    builder_emit_line(builder, builder->cursor, builder->line_width);
    builder->cursor += 1U;
    builder->line_begin = builder->cursor;
    builder->consumed += 1U;
    builder->line_start = builder->consumed;
    builder->line_width = 0.0F;
    builder->last_break = SIZE_MAX;
}

static void builder_soft_break(mano_layout_builder_t *builder) {
    const size_t split = builder->last_break != SIZE_MAX &&
                                 builder->last_break > builder->line_begin
                             ? builder->last_break
                             : builder->cursor;

    const float emitted =
        split == builder->cursor ? builder->line_width : builder->break_width;

    builder_emit_line(builder, split, emitted);

    const size_t overflow = builder->cursor;

    builder->line_begin = split;

    while (builder->line_begin < builder->size &&
           builder->text[builder->line_begin] == ' ') {
        builder->line_begin += 1U;
    }

    if (builder->line_begin < overflow) {
        size_t tail = 0U;

        for (size_t probe = builder->line_begin; probe < overflow;) {
            probe +=
                mano_utf8_decode(builder->text, builder->size, probe).length;

            tail += 1U;
        }

        builder->consumed -= tail;
    } else {
        builder->consumed += builder->line_begin - overflow;
    }

    builder->cursor = builder->line_begin;
    builder->line_start = builder->consumed;
    builder->line_width = 0.0F;
    builder->last_break = SIZE_MAX;
}

static void builder_push_unit(mano_layout_builder_t *builder,
                              const mano_layout_unit_t *unit) {
    if (unit->kind == MANO_LAYOUT_UNIT_LINE_BREAK) {
        builder_break_line(builder);
        return;
    }

    if (builder->wrap && builder->limit > 0.0F &&
        builder->line_width + unit->advance > builder->limit &&
        builder->cursor > builder->line_begin) {
        builder_soft_break(builder);
        return;
    }

    builder->line_width += unit->advance;
    builder->consumed += 1U;

    if (unit->kind == MANO_LAYOUT_UNIT_SPACE) {
        builder->last_break = unit->offset + unit->length;
        builder->break_width = builder->line_width;
    } else if (unit->kind == MANO_LAYOUT_UNIT_WIDE) {
        builder->last_break = unit->offset;
        builder->break_width = builder->line_width - unit->advance;
    }

    builder->cursor = unit->offset + unit->length;
}

static bool builder_next_unit(mano_layout_builder_t *builder,
                              mano_layout_unit_t *unit) {
    if (builder->cursor >= builder->size) {
        return false;
    }

    if (builder->text[builder->cursor] == '\n') {
        *unit = (mano_layout_unit_t){
            .offset = builder->cursor,
            .length = 1U,
            .advance = 0.0F,
            .kind = MANO_LAYOUT_UNIT_LINE_BREAK,
        };

        return true;
    }

    const mano_utf8_codepoint_t decoded =
        mano_utf8_decode(builder->text, builder->size, builder->cursor);

    const float advance = mano_text_engine_state_advance_of(
        builder->state, builder->face, decoded.code, builder->font_size);

    *unit = (mano_layout_unit_t){
        .offset = builder->cursor,
        .length = decoded.length,
        .advance = advance,
        .kind = mano_layout_unit_kind_of(decoded.code),
    };

    return true;
}

static float builder_line_height(const mano_layout_builder_t *builder) {
    return builder->style->line_height > 0.0F
               ? builder->style->line_height
               : mano_text_engine_state_natural_line_height(
                     builder->state, builder->face, builder->font_size);
}

static void builder_finish(mano_layout_builder_t *builder) {
    builder_emit_line(builder, builder->size, builder->line_width);

    if (builder->ellipsis && !builder->wrap && builder->limit > 0.0F &&
        builder->out->count > 0U && builder->out->width > builder->limit) {
        mano_text_row_t *row = &builder->out->items[builder->out->count - 1U];

        if (row->size > 0U) {
            float visible = 0.0F;
            size_t end = 0U;

            const float ellipsis_width = mano_text_engine_state_advance_of(
                builder->state, builder->face, MANO_TEXT_ELLIPSIS_CODEPOINT,
                builder->font_size);

            while (end < row->size) {
                const mano_utf8_codepoint_t decoded =
                    mano_utf8_decode(row->text, row->size, end);

                const float advance = mano_text_engine_state_advance_of(
                    builder->state, builder->face, decoded.code,
                    builder->font_size);

                if (visible + advance + ellipsis_width > builder->limit) {
                    break;
                }

                visible += advance;
                end += decoded.length;
            }

            const float shown = visible + ellipsis_width;
            const size_t ellipsis_size = sizeof(MANO_TEXT_ELLIPSIS) - 1U;
            char *shortened = (char *)malloc(end + ellipsis_size + 1U);

            if (shortened != NULL) {
                memcpy(shortened, row->text, end);
                memcpy(shortened + end, MANO_TEXT_ELLIPSIS, ellipsis_size);
                shortened[end + ellipsis_size] = '\0';
                free(row->text);
                row->text = shortened;
                row->size = end + ellipsis_size;
                row->width = shown;

                builder->out->width =
                    builder->limit < shown ? builder->limit : shown;
            }
        }
    }

    const float line_height = builder_line_height(builder);
    const float gap = builder->style->line_gap;
    const float line_count = (float)builder->out->count;

    builder->out->height =
        (line_count * line_height) +
        (gap * (line_count > 1.0F ? line_count - 1.0F : 0.0F));
}

mano_status_t mano_text_layout_build(mano_text_engine_state_t *state,
                                     const char *text, size_t size,
                                     const mano_text_style_t *style,
                                     float width, bool wrap, bool ellipsis,
                                     mano_text_layout_t *out) {
    if (state == NULL || style == NULL || out == NULL ||
        (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_text_layout_clear(out);

    mano_layout_builder_t builder = {
        .state = state,
        .style = style,
        .text = text != NULL ? text : "",
        .size = size,
        .out = out,
        .face =
            mano_text_rasterizer_canonical_face(state->rasterizer, style->face),
        .font_size = (float)style->size,
        .limit = width > 0.0F ? width : 0.0F,
        .wrap = wrap,
        .ellipsis = ellipsis,
        .last_break = SIZE_MAX,
    };

    mano_layout_unit_t unit;

    while (builder_next_unit(&builder, &unit)) {
        builder_push_unit(&builder, &unit);
    }

    builder_finish(&builder);
    return MANO_OK;
}
