#ifndef MANO_ENGINE_UI_TEXT_EDIT_BUFFER_H
#define MANO_ENGINE_UI_TEXT_EDIT_BUFFER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/widget_common.h"

/// Keeps a field's caret and anchor inside the text it now holds; a screen may
/// replace the text while the field is focused, and a later erase must not
/// trust a stale offset.
void mano_text_edit_buffer_clamp_text_offsets(const char *text, size_t size,
                                              mano_widget_state_t *state);

/// Drops the selection of a field that lost the focus, so the highlight never
/// outlives the editing session and paints over an idle field.
void mano_text_edit_buffer_drop_idle_selection(mano_widget_state_t *state,
                                               bool focused);

/// Replaces the selected range with `inserted` after dropping the characters
/// `charset` rejects and moves the caret there, folding the anchor; the edit is
/// refused when the result would exceed `max_length` (zero is unlimited).
/// On success `text` is grown with `realloc` and the new size and capacity are
/// written back; on failure the text is untouched.
/// @return OK, ERR_INVALID for a NULL argument, an empty accepted text or a
/// result that would exceed `max_length` (the refusal), or ERR_ALLOC.
mano_status_t mano_text_edit_buffer_text_insert(mano_text_buffer_t *text,
                                                size_t *caret, size_t *anchor,
                                                const char *inserted,
                                                size_t inserted_size,
                                                size_t max_length,
                                                mano_text_charset_t charset);

/// Removes the selected bytes and folds both carets onto the cut point; reports
/// whether there was a selection at all.
bool mano_text_edit_buffer_erase_selected_text(mano_text_buffer_t *text,
                                               size_t *caret, size_t *anchor);

/// Removes the code point before the caret and folds both carets onto it.
bool mano_text_edit_buffer_erase_previous_codepoint(mano_text_buffer_t *text,
                                                    mano_widget_state_t *state);

/// Removes the code point after the caret and leaves both carets where they
/// are.
bool mano_text_edit_buffer_erase_next_codepoint(mano_text_buffer_t *text,
                                                size_t *caret);

/// Puts the selected bytes on the clipboard.
/// @return OK, ERR_NOT_FOUND when there is no selection to copy, or ERR_ALLOC.
mano_status_t mano_text_edit_buffer_copy_selection(const char *text,
                                                   size_t size, size_t caret,
                                                   size_t anchor);

/// @return OK and the clipboard text, which the caller frees, or ERR_NOT_FOUND
/// when the platform hands out none, or ERR_ALLOC.
mano_text_result_t mano_text_edit_buffer_clipboard_text(void);

/// Selects the whole text.
void mano_text_edit_buffer_select_all(const char *text, size_t size,
                                      mano_widget_state_t *state);

/// Deletes the selection, or the code point before the caret.
bool mano_text_edit_buffer_erase_backward(mano_text_buffer_t *text,
                                          mano_widget_state_t *state);

/// Deletes the selection, or the code point after the caret.
bool mano_text_edit_buffer_erase_forward(mano_text_buffer_t *text,
                                         mano_widget_state_t *state);

#endif // MANO_ENGINE_UI_TEXT_EDIT_BUFFER_H
