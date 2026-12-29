#ifndef MANO_ENGINE_UI_TEXT_LAYOUT_H
#define MANO_ENGINE_UI_TEXT_LAYOUT_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/text_layout_types.h"
#include "manotete/engine/ui/widget_common.h"

/// Zeroes a layout so a stack-allocated one can be released safely.
void mano_text_layout_init(mano_text_layout_t *layout);

/// Releases every row's text and the row array, then zeroes the layout; NULL is
/// a no-op.
void mano_text_layout_release(mano_text_layout_t *layout);

/// Drops every row but keeps the row array for a later layout.
void mano_text_layout_clear(mano_text_layout_t *layout);

/// Appends one row copied from `text` of `size` bytes at `start` with `width`.
/// @return OK or ERR_ALLOC.
mano_status_t mano_text_layout_add_row(mano_text_layout_t *layout,
                                       const char *text, size_t size,
                                       size_t start, float width);

/// Maps a source byte offset of `text` to the visual row that paints it and the
/// byte column inside that row; an offset that sits in spaces a wrap dropped,
/// or on the '\n' ending the row, clamps to that row's end instead of jumping
/// to the next one.
mano_text_row_position_t mano_text_row_at(const mano_text_layout_t *layout,
                                          const char *text, size_t size,
                                          size_t offset);

/// Maps a `text_row_position` back to the source byte offset of `text`; a row
/// or column past the layout clamps to its end.
size_t mano_text_offset_at(const mano_text_layout_t *layout, const char *text,
                           size_t size, mano_text_row_position_t position);

/// Resolves every row's source byte span in one walk over `text`, because
/// turning a row's code point index into a byte offset by rescanning the run
/// from its first byte makes painting a selection cost rows times the run
/// length. A row never starts before the previous one ends, so the walk never
/// has to go back.
/// @param layout Layout whose rows are measured.
/// @param text Source run the layout was built from.
/// @param size Byte length of `text`.
/// @param out Receives the spans; its `items` are `malloc`ed and owned by the
/// caller, who releases them with `free`.
/// @return OK or ERR_ALLOC.
mano_status_t mano_row_byte_spans(const mano_text_layout_t *layout,
                                  const char *text, size_t size,
                                  mano_row_byte_spans_t *out);

#endif // MANO_ENGINE_UI_TEXT_LAYOUT_H
