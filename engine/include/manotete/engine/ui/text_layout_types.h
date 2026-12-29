#ifndef MANO_ENGINE_UI_TEXT_LAYOUT_TYPES_H
#define MANO_ENGINE_UI_TEXT_LAYOUT_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/text_atlas_types.h"

/// Maximum number of cached text layouts one text engine keeps.
#define MANO_TEXT_MAX_CACHE_ENTRIES 1024

/// Floor for the natural line height: full-width glyphs fill the em, so a font
/// whose ascent plus descent falls short would overlap the next line.
#define MANO_TEXT_WIDE_LINE_RATIO 1.2F

/// The ellipsis that marks a shortened run; the layout and `elide` both append
/// it, so the code point and the encoded bytes live along the layout itself.
#define MANO_TEXT_ELLIPSIS_CODEPOINT 0x2026U

/// UTF-8 encoding of U+2026 HORIZONTAL ELLIPSIS.
#define MANO_TEXT_ELLIPSIS "\xE2\x80\xA6"

/// One visual row of a laid-out text run. `text` is `malloc`ed, NUL-terminated
/// and owned by the layout; `start` is the source code point index where the
/// row began.
typedef struct mano_text_row {
    char *text;
    size_t size;
    float width;
    size_t start;
} mano_text_row_t;

/// The rows a text run wraps into, plus its widest row and total height in dp.
/// The `items` block is `malloc`ed with `capacity` rows and owned by the
/// layout.
typedef struct mano_text_layout {
    mano_text_row_t *items;
    size_t count;
    size_t capacity;
    float width;
    float height;
} mano_text_layout_t;

/// A caret position in the laid-out text: the visual row and the byte column
/// inside that row's text, which is what caret_offset/caret_index read.
typedef struct mano_text_row_position {
    size_t row;
    size_t column;
} mano_text_row_position_t;

/// The painted row band a click or a caret maps through: the first row's top
/// and the step between rows travel as one value, so neither can be swapped
/// for the other or for a raw y coordinate.
typedef struct mano_text_row_grid {
    float first_top;
    float row_step;
} mano_text_row_grid_t;

/// The caret's visual spot: its row, the byte column inside that row's text,
/// and the horizontal and vertical offsets the paint uses for both.
typedef struct mano_text_caret_spot {
    size_t row;
    size_t column;
    float x;
    float top;
} mano_text_caret_spot_t;

/// One cached layout with the clock reading of its last use and the number of
/// callers currently borrowing its rows.
typedef struct mano_layout_cache_entry {
    uint64_t key;
    uint64_t used;
    unsigned borrow;
    mano_text_layout_t layout;
} mano_layout_cache_entry_t;

/// One cached glyph with the clock reading of its last use.
typedef struct mano_glyph_cache_entry {
    uint64_t key;
    uint64_t used;
    mano_text_glyph_t glyph;
} mano_glyph_cache_entry_t;

#endif // MANO_ENGINE_UI_TEXT_LAYOUT_TYPES_H
