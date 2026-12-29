#include "manotete/engine/ui/text_area_mapping.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_unicode.h"

static void scan_run(const mano_text_row_t *line, size_t probe,
                     bool (*stop)(uint32_t), size_t *begin, size_t *end) {
    *begin = probe;
    *end = probe;

    while (*begin > 0U) {
        const size_t previous =
            mano_utf8_previous(line->text, line->size, *begin);

        const uint32_t code =
            mano_utf8_decode(line->text, line->size, previous).code;

        if (stop(code)) {
            break;
        }

        *begin = previous;
    }

    while (*end < line->size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(line->text, line->size, *end);

        if (stop(decoded.code)) {
            break;
        }

        *end += decoded.length;
    }
}

static bool stop_non_space(uint32_t code) { return code != 0x20U; }

static bool stop_space_or_wide(uint32_t code) {
    return code == 0x20U || mano_text_is_wide(code);
}

static void word_bounds(const mano_text_row_t *line, size_t probe,
                        size_t *begin, size_t *end) {
    const uint32_t clicked =
        mano_utf8_decode(line->text, line->size, probe).code;

    if (mano_text_is_wide(clicked)) {
        *begin = probe;

        *end = probe + (clicked >= 0x10000U ? 4U
                        : clicked >= 0x800U ? 3U
                        : clicked >= 0x80U  ? 2U
                                            : 1U);

        return;
    }

    if (clicked == 0x20U) {
        scan_run(line, probe, stop_non_space, begin, end);
        return;
    }

    scan_run(line, probe, stop_space_or_wide, begin, end);
}

size_t mano_text_area_row_at_y(const mano_text_layout_t *layout,
                               mano_text_row_grid_t grid, float y) {
    size_t row = 0U;
    float top = grid.first_top;

    if (layout == NULL) {
        return 0U;
    }

    while (row + 1U < layout->count && y >= top + grid.row_step) {
        top += grid.row_step;
        row += 1U;
    }

    return row;
}

mano_text_row_position_t mano_text_area_pointer_position(
    mano_text_engine_t *engine, const mano_text_layout_t *layout,
    const mano_text_style_t *style, mano_rect_t content, float scroll_shown,
    float row_step, mano_point_t at) {
    if (layout == NULL || layout->count == 0U) {
        return (mano_text_row_position_t){0, 0};
    }

    const size_t row =
        mano_text_area_row_at_y(layout,
                                (mano_text_row_grid_t){
                                    .first_top = content.y - scroll_shown,
                                    .row_step = row_step,
                                },
                                at.y);

    return (mano_text_row_position_t){
        .row = row,
        .column = mano_text_engine_caret_index(engine, layout->items[row].text,
                                               layout->items[row].size, style,
                                               at.x - content.x),
    };
}

size_t mano_text_area_offset_at_pointer(mano_text_engine_t *engine,
                                        const mano_text_layout_t *layout,
                                        const char *text, size_t size,
                                        const mano_text_style_t *style,
                                        mano_rect_t content, float scroll_shown,
                                        float row_step, mano_point_t at) {
    const mano_text_row_position_t position = mano_text_area_pointer_position(
        engine, layout, style, content, scroll_shown, row_step, at);

    return mano_text_offset_at(layout, text, size, position);
}

mano_text_caret_spot_t
mano_text_area_caret_spot_of(mano_text_engine_t *engine,
                             const mano_text_layout_t *layout, const char *text,
                             size_t size, const mano_text_style_t *style,
                             mano_text_row_grid_t grid, size_t offset) {
    if (layout == NULL || layout->count == 0U) {
        return (mano_text_caret_spot_t){
            .row = 0, .column = 0, .x = 0.0F, .top = grid.first_top};
    }

    const mano_text_row_position_t position =
        mano_text_row_at(layout, text, size, offset);

    const mano_text_row_t *line = &layout->items[position.row];

    const float x = mano_text_engine_caret_offset(
        engine, line->text, line->size, style, position.column);

    const float top = grid.first_top + ((float)position.row * grid.row_step);

    return (mano_text_caret_spot_t){
        .row = position.row,
        .column = position.column,
        .x = x,
        .top = top,
    };
}

bool mano_text_area_word_at(const mano_text_layout_t *layout, const char *text,
                            size_t size, mano_text_row_position_t position,
                            size_t *begin, size_t *end) {
    if (layout == NULL || layout->count == 0U || begin == NULL || end == NULL) {
        return false;
    }

    const size_t row =
        position.row < layout->count ? position.row : layout->count - 1U;

    const mano_text_row_t *line = &layout->items[row];

    const size_t empty = mano_text_offset_at(
        layout, text, size,
        (mano_text_row_position_t){.row = row, .column = 0});

    if (line->size == 0U) {
        *begin = empty;
        *end = empty;
        return false;
    }

    const size_t probe =
        position.column < line->size
            ? position.column
            : mano_utf8_previous(line->text, line->size, line->size);

    size_t from = 0U;
    size_t to = 0U;
    word_bounds(line, probe, &from, &to);

    *begin = mano_text_offset_at(
        layout, text, size,
        (mano_text_row_position_t){.row = row, .column = from});

    *end = mano_text_offset_at(
        layout, text, size,
        (mano_text_row_position_t){.row = row, .column = to});

    return *begin < *end;
}
