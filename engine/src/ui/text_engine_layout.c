#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_layout_builder.h"

void mano_text_layout_init(mano_text_layout_t *layout) {
    if (layout != NULL) {
        memset(layout, 0, sizeof(*layout));
    }
}

void mano_text_layout_release(mano_text_layout_t *layout) {
    if (layout == NULL) {
        return;
    }

    for (size_t index = 0U; index < layout->count; ++index) {
        free(layout->items[index].text);
    }

    free(layout->items);
    mano_text_layout_init(layout);
}

void mano_text_layout_clear(mano_text_layout_t *layout) {
    if (layout == NULL) {
        return;
    }

    for (size_t index = 0U; index < layout->count; ++index) {
        free(layout->items[index].text);
    }

    layout->count = 0U;
    layout->width = 0.0F;
    layout->height = 0.0F;
}

mano_status_t mano_text_layout_add_row(mano_text_layout_t *layout,
                                       const char *text, size_t size,
                                       size_t start, float width) {
    if (layout == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (layout->count >= layout->capacity) {
        const size_t grown =
            layout->capacity == 0U ? 8U : layout->capacity * 2U;

        mano_text_row_t *items = (mano_text_row_t *)realloc(
            layout->items, grown * sizeof(mano_text_row_t));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        layout->items = items;
        layout->capacity = grown;
    }

    char *copy = (char *)malloc(size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';

    layout->items[layout->count].text = copy;
    layout->items[layout->count].size = size;
    layout->items[layout->count].width = width;
    layout->items[layout->count].start = start;
    layout->count += 1U;

    return MANO_OK;
}

const mano_text_layout_t *mano_text_engine_state_get_layout(
    mano_text_engine_state_t *state, const char *text, size_t size,
    const mano_text_style_t *style, float width, bool wrap, bool ellipsis) {
    if (state == NULL || state->layouts == NULL || style == NULL ||
        (text == NULL && size != 0U)) {
        return NULL;
    }

    const int32_t fields[8] = {
        (int32_t)style->size,
        (int32_t)style->face,
        (int32_t)style->align,
        wrap ? 1 : 0,
        ellipsis ? 1 : 0,
        (int32_t)lroundf(style->line_height * 4.0F),
        (int32_t)lroundf(style->line_gap * 4.0F),
        (int32_t)lroundf(width * 4.0F),
    };

    const uint64_t key = mano_text_layout_key(
        text, size, fields, sizeof(fields) / sizeof(fields[0]));

    for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
        mano_layout_cache_entry_t *entry = state->layouts[index];

        if (entry != NULL && entry->key == key) {
            entry->used = ++state->layout_clock;
            entry->borrow += 1U;
            return &entry->layout;
        }
    }

    size_t slot = MANO_TEXT_MAX_CACHE_ENTRIES;

    for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
        if (state->layouts[index] == NULL) {
            slot = index;
            break;
        }
    }

    if (slot == MANO_TEXT_MAX_CACHE_ENTRIES) {
        mano_text_layout_evict(state);

        for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
            if (state->layouts[index] == NULL) {
                slot = index;
                break;
            }
        }
    }

    mano_layout_cache_entry_t *entry = (mano_layout_cache_entry_t *)calloc(
        1U, sizeof(mano_layout_cache_entry_t));

    if (entry == NULL) {
        return NULL;
    }

    mano_text_layout_init(&entry->layout);

    if (mano_text_layout_build(state, text, size, style, width, wrap, ellipsis,
                               &entry->layout) != MANO_OK) {
        mano_text_layout_release(&entry->layout);
        free(entry);
        return NULL;
    }

    entry->key = key;
    entry->used = ++state->layout_clock;
    entry->borrow = 1U;

    // Every slot is currently borrowed, so this layout lives only for the one
    // caller and is freed by release_layout.
    if (slot == MANO_TEXT_MAX_CACHE_ENTRIES) {
        return &entry->layout;
    }

    state->layouts[slot] = entry;
    return &entry->layout;
}

void mano_text_engine_state_release_layout(mano_text_engine_state_t *state,
                                           const mano_text_layout_t *layout) {
    if (state == NULL || layout == NULL || state->layouts == NULL) {
        return;
    }

    for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
        mano_layout_cache_entry_t *entry = state->layouts[index];

        if (entry != NULL && &entry->layout == layout) {
            if (entry->borrow > 0U) {
                entry->borrow -= 1U;
            }

            return;
        }
    }

    // A transient entry allocated while every slot was borrowed.
    mano_layout_cache_entry_t *entry =
        (mano_layout_cache_entry_t *)((char *)layout -
                                      offsetof(mano_layout_cache_entry_t,
                                               layout));

    mano_text_layout_release(&entry->layout);
    free(entry);
}

void mano_text_engine_state_clear_layouts(mano_text_engine_state_t *state) {
    if (state == NULL || state->layouts == NULL) {
        return;
    }

    for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
        if (state->layouts[index] != NULL) {
            mano_text_layout_release(&state->layouts[index]->layout);
            free(state->layouts[index]);
            state->layouts[index] = NULL;
        }
    }
}

mano_text_row_position_t mano_text_row_at(const mano_text_layout_t *layout,
                                          const char *text, size_t size,
                                          size_t offset) {
    if (layout == NULL || layout->count == 0U) {
        return (mano_text_row_position_t){0, 0};
    }

    const size_t index = mano_utf8_codepoints_before(
        text != NULL ? text : "", size, offset < size ? offset : size);

    size_t row = 0U;

    while (row + 1U < layout->count && layout->items[row + 1U].start <= index) {
        row += 1U;
    }

    const mano_text_row_t *line = &layout->items[row];

    const size_t column_codepoints =
        index > line->start ? index - line->start : 0U;

    const size_t column =
        mano_utf8_byte_at(line->text, line->size, column_codepoints);

    return (mano_text_row_position_t){
        .row = row,
        .column = column < line->size ? column : line->size,
    };
}

size_t mano_text_offset_at(const mano_text_layout_t *layout, const char *text,
                           size_t size, mano_text_row_position_t position) {
    if (layout == NULL || layout->count == 0U) {
        return 0U;
    }

    const size_t row =
        position.row < layout->count ? position.row : layout->count - 1U;

    const mano_text_row_t *line = &layout->items[row];

    const size_t column =
        position.column < line->size ? position.column : line->size;

    const size_t index = line->start + mano_utf8_codepoints_before(
                                           line->text, line->size, column);

    const size_t result =
        mano_utf8_byte_at(text != NULL ? text : "", size, index);

    return result < size ? result : size;
}

mano_status_t mano_row_byte_spans(const mano_text_layout_t *layout,
                                  const char *text, size_t size,
                                  mano_row_byte_spans_t *out) {
    if (layout == NULL || out == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    out->items = NULL;
    out->count = 0U;
    out->capacity = 0U;

    if (layout->count == 0U) {
        return MANO_OK;
    }

    mano_row_byte_span_t *spans = (mano_row_byte_span_t *)calloc(
        layout->count, sizeof(mano_row_byte_span_t));

    if (spans == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t cursor = 0U;
    size_t index = 0U;

    for (size_t row = 0U; row < layout->count; ++row) {
        const size_t start = layout->items[row].start;

        while (index < start && cursor < size) {
            cursor = mano_utf8_next(text, size, cursor);
            index += 1U;
        }

        spans[row].begin = cursor;

        const size_t length = layout->items[row].size;

        const size_t target =
            start + mano_utf8_codepoints_before(layout->items[row].text, length,
                                                length);

        while (index < target && cursor < size) {
            cursor = mano_utf8_next(text, size, cursor);
            index += 1U;
        }

        spans[row].end = cursor;
    }

    out->items = spans;
    out->count = layout->count;
    out->capacity = layout->count;

    return MANO_OK;
}
