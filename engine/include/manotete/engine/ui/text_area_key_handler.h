#ifndef MANO_ENGINE_UI_TEXT_AREA_KEY_HANDLER_H
#define MANO_ENGINE_UI_TEXT_AREA_KEY_HANDLER_H

#include "manotete/engine/ui/text_area_session.h"

/// The multi-line editor whose caret and undo history key presses drive.
typedef struct mano_text_area_editor mano_text_area_editor_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Consumes keys and committed text input for one text area editor, including
/// caret motion, clipboard commands and undo/redo.
void mano_text_area_key_handler_run(mano_text_area_editor_t *editor,
                                    mano_frame_t *frame,
                                    mano_surface_painter_t *painter,
                                    mano_text_area_session_t *session);

#endif // MANO_ENGINE_UI_TEXT_AREA_KEY_HANDLER_H
