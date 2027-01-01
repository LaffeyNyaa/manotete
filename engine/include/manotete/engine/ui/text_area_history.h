#ifndef MANO_ENGINE_UI_TEXT_AREA_HISTORY_H
#define MANO_ENGINE_UI_TEXT_AREA_HISTORY_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/text_area_session.h"

/// The undo/redo history and editing operations of the multi-line text area.
/// The handle is opaque and owned by the text area editor.
typedef struct mano_text_area_history mano_text_area_history_t;

/// Creates an empty history bound to no session.
/// @return The history, or NULL when it cannot be allocated.
mano_text_area_history_t *mano_text_area_history_create(void);

/// Releases every snapshot and the history; NULL is a no-op.
void mano_text_area_history_destroy(mano_text_area_history_t *history);

/// Binds the session whose buffer and widget state the history edits.
void mano_text_area_history_bind(mano_text_area_history_t *history,
                                 mano_text_area_session_t *session);

/// Snapshots at most one undo step per frame however many edits the frame
/// lands, and drops the history of a buffer the screen swapped underneath it.
void mano_text_area_history_record(mano_text_area_history_t *history);

/// Applies an insertion on a copy, so a refused edit records no undo step and
/// leaves the buffer and the selection bit for bit untouched.
/// @return OK, or the refusal / allocation failure of the underlying insert.
mano_status_t mano_text_area_history_insert(mano_text_area_history_t *history,
                                            const char *incoming,
                                            size_t incoming_size);

/// @return True when Cutting, Backspace, or Delete replaced the selection.
bool mano_text_area_history_erase_selection(mano_text_area_history_t *history);

/// Undo and redo are mirrors of each other: one stack feeds the other and the
/// restored snapshot carries the selection that belonged to it.
void mano_text_area_history_replay(mano_text_area_history_t *history,
                                   bool forward);

/// Validates the history against the buffer only on the frame undo or redo is
/// used, so an idle frame never scans and copies a large text.
/// @return True when the history already matches the current buffer.
bool mano_text_area_history_synced(mano_text_area_history_t *history);

/// Stores the current text as the history's baseline snapshot, called after a
/// frame of edits changed the buffer.
void mano_text_area_history_refresh_text(mano_widget_state_t *state,
                                         const mano_text_buffer_t *text);

#endif // MANO_ENGINE_UI_TEXT_AREA_HISTORY_H
