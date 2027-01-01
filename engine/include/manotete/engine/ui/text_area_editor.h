#ifndef MANO_ENGINE_UI_TEXT_AREA_EDITOR_H
#define MANO_ENGINE_UI_TEXT_AREA_EDITOR_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/text_layout_types.h"
#include "manotete/engine/ui/widget_common.h"

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// The single-line text field widget of a frame; owned by the frame.
typedef struct mano_text_field_widget mano_text_field_widget_t;

/// The multi-line editor's session, undo history, key handling and painting.
/// The handle is opaque and owned by the text area widget.
typedef struct mano_text_area_editor mano_text_area_editor_t;

/// Creates the editor bound to `frame`, `painter` and `fields`, all of which
/// must outlive it.
/// @return The editor, or NULL when it cannot be allocated.
mano_text_area_editor_t *
mano_text_area_editor_create(mano_frame_t *frame,
                             mano_surface_painter_t *painter,
                             mano_text_field_widget_t *fields);

/// Releases `editor`; NULL is a no-op.
void mano_text_area_editor_destroy(mano_text_area_editor_t *editor);

/// Binds the session for the next `run`.
void mano_text_area_editor_bind(mano_text_area_editor_t *editor,
                                mano_text_area_session_t *session);

/// Runs one frame of the multi-line editor and returns what it consumed.
mano_text_input_result_t
mano_text_area_editor_run(mano_text_area_editor_t *editor);

/// @return This frame's layout at the area's content width, borrowed from the
/// text engine's cache until the next layout call or the end of `run`.
const mano_text_layout_t *
mano_text_area_editor_layout(const mano_text_area_editor_t *editor);

/// Snapshots at most one undo step per frame however many edits the frame
/// lands, and drops the history of a buffer the screen swapped underneath it.
void mano_text_area_editor_record(mano_text_area_editor_t *editor);

/// Applies an insertion on a copy, so a refused edit records no undo step and
/// leaves the buffer and the selection bit for bit untouched.
/// @return OK, or the refusal / allocation failure of the underlying insert.
mano_status_t mano_text_area_editor_insert(mano_text_area_editor_t *editor,
                                           const char *incoming,
                                           size_t incoming_size);

/// @return True when Cutting, Backspace, or Delete replaced the selection.
bool mano_text_area_editor_erase_selection(mano_text_area_editor_t *editor);

/// Undo and redo are mirrors of each other: one stack feeds the other and the
/// restored snapshot carries the selection that belonged to it.
void mano_text_area_editor_replay(mano_text_area_editor_t *editor,
                                  bool forward);

/// Validates the history against the buffer only on the frame undo or redo is
/// used, so an idle frame never scans and copies a large text.
/// @return True when the history already matches the current buffer.
bool mano_text_area_editor_history_synced(mano_text_area_editor_t *editor);

/// Moves the caret to `offset`, optionally extending the selection.
void mano_text_area_editor_move_to(mano_text_area_editor_t *editor,
                                   size_t offset, bool extend);

/// Consumes keys and committed text input for the bound session.
void mano_text_area_editor_handle_keys(mano_text_area_editor_t *editor);

#endif // MANO_ENGINE_UI_TEXT_AREA_EDITOR_H
