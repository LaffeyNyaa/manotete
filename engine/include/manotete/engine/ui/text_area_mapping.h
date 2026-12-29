#ifndef MANO_ENGINE_UI_TEXT_AREA_MAPPING_H
#define MANO_ENGINE_UI_TEXT_AREA_MAPPING_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout_types.h"
#include "manotete/engine/ui/types.h"

/// @return The visual row whose band holds `y`, taken from the row tops the
/// area painted with the eased scroll, so a click aims at the pixels on screen.
size_t mano_text_area_row_at_y(const mano_text_layout_t *layout,
                               mano_text_row_grid_t grid, float y);

/// The caret position a pointer hit on the painted rows.
mano_text_row_position_t mano_text_area_pointer_position(
    mano_text_engine_t *engine, const mano_text_layout_t *layout,
    const mano_text_style_t *style, mano_rect_t content, float scroll_shown,
    float row_step, mano_point_t at);

/// @return The source byte offset under a pointer position.
size_t mano_text_area_offset_at_pointer(mano_text_engine_t *engine,
                                        const mano_text_layout_t *layout,
                                        const char *text, size_t size,
                                        const mano_text_style_t *style,
                                        mano_rect_t content, float scroll_shown,
                                        float row_step, mano_point_t at);

/// @return The caret's visual spot for a source byte offset.
mano_text_caret_spot_t
mano_text_area_caret_spot_of(mano_text_engine_t *engine,
                             const mano_text_layout_t *layout, const char *text,
                             size_t size, const mano_text_style_t *style,
                             mano_text_row_grid_t grid, size_t offset);

/// The source byte range of the word under a click on one visual row: a run of
/// code points that are neither wide nor a space, a single wide code point, or
/// a run of spaces, so a double click selects what the row paints.
/// @return True when the row holds a word; false for an empty layout.
bool mano_text_area_word_at(const mano_text_layout_t *layout, const char *text,
                            size_t size, mano_text_row_position_t position,
                            size_t *begin, size_t *end);

#endif // MANO_ENGINE_UI_TEXT_AREA_MAPPING_H
