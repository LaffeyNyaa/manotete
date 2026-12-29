#ifndef MANO_ENGINE_UI_TEXT_LAYOUT_BUILDER_H
#define MANO_ENGINE_UI_TEXT_LAYOUT_BUILDER_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/text_engine_state_types.h"
#include "manotete/engine/ui/text_layout_types.h"
#include "manotete/engine/ui/types.h"

/// What the placer may do to one scanned unit: a space offers a break after
/// itself, a wide glyph offers a break before itself, and a break unit owes a
/// row of its own regardless of width.
typedef enum mano_layout_unit_kind {
    MANO_LAYOUT_UNIT_NARROW = 0,
    MANO_LAYOUT_UNIT_SPACE,
    MANO_LAYOUT_UNIT_WIDE,
    MANO_LAYOUT_UNIT_LINE_BREAK
} mano_layout_unit_kind_t;

/// Identifies one cached layout: the hash covers the run text and every style
/// field or box width that changes a row, so two runs share an entry only when
/// their rows would come out the same.
/// @param text Run text; may be NULL when `size` is zero.
/// @param size Byte length of `text`.
/// @param fields Style and width fields folded into the key.
/// @param field_count Number of `fields`.
/// @return The 64-bit cache key.
uint64_t mano_text_layout_key(const char *text, size_t size,
                              const int32_t *fields, size_t field_count);

/// Drops one layout so the cache can take a new one, probing a bounded prefix
/// for the oldest entry that nobody currently borrows.
void mano_text_layout_evict(mano_text_engine_state_t *state);

/// Classifies a code point for the placer. A space wins over its wide flag so
/// an ideographic space still offers a break after itself rather than before.
mano_layout_unit_kind_t mano_layout_unit_kind_of(uint32_t codepoint);

/// Builds the rows of one run in a single pass, resolving the ellipsis rule and
/// stacked row heights once the row count is final.
/// @param state Glyph metrics used to measure each unit.
/// @param text Run text; may be NULL when `size` is zero.
/// @param size Byte length of `text`.
/// @param style Style of the run.
/// @param width Box width in dp; zero disables wrapping.
/// @param wrap Whether to wrap at `width`.
/// @param ellipsis Whether to shorten the final row with an ellipsis.
/// @param out Receives the rows; cleared before building.
/// @return OK or ERR_ALLOC.
mano_status_t mano_text_layout_build(mano_text_engine_state_t *state,
                                     const char *text, size_t size,
                                     const mano_text_style_t *style,
                                     float width, bool wrap, bool ellipsis,
                                     mano_text_layout_t *out);

#endif // MANO_ENGINE_UI_TEXT_LAYOUT_BUILDER_H
