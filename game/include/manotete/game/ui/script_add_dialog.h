#ifndef MANO_GAME_UI_SCRIPT_ADD_DIALOG_H
#define MANO_GAME_UI_SCRIPT_ADD_DIALOG_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_session mano_session_t;

/// Rebuilds the library options when the dialog has none yet and preselects
/// the first one, so the dropdown never opens on a blank choice.
void mano_script_add_dialog_refresh_library_options(
    const mano_play_view_state_t *view, const mano_session_t *session);

/// Draws the library dropdown row, or the localized empty hint while the
/// library holds no script at all.
void mano_script_add_dialog_draw_library_row(const mano_frame_t *frame,
                                             const mano_play_view_state_t *view,
                                             mano_rect_t dropdown_row,
                                             bool ready, float opacity);

/// Applies the footer's answer: Confirm asks the room for the chosen script
/// and clears the dialog's transient state, Cancel only clears it.
void mano_script_add_dialog_apply_add_result(const mano_frame_t *frame,
                                             const mano_play_view_state_t *view,
                                             const mano_session_t *session,
                                             mano_dialog_action_t action,
                                             bool ready, bool addable);

#endif // MANO_GAME_UI_SCRIPT_ADD_DIALOG_H
