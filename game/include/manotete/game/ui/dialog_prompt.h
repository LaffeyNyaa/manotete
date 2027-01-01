#ifndef MANO_GAME_UI_DIALOG_PROMPT_H
#define MANO_GAME_UI_DIALOG_PROMPT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/dialog_prompt_types.h"
#include "manotete/game/ui/form_types.h"

/// Height the prompt's centered panel asks for, measured from its wrapped
/// body text.
float mano_dialog_prompt_height(const mano_frame_t *frame, const char *text,
                                size_t text_size);

/// Draws one centered prompt dialog: dimmed backdrop, titled panel with the
/// section-size title, a body that wraps and scrolls once it outgrows the
/// panel, and the pinned footer with Confirm or Delete on the left and Cancel
/// on the right (or a single full-width confirm when `cancel` is false).
/// Escape answers CANCEL even without a Cancel button; Enter answers CONFIRM
/// unless `confirm_disabled` holds. Both keys are consumed only while `ready`
/// is true, so an incoming or outgoing dialog never steals them. Controls are
/// inert until `ready`; the dialog keeps drawing while it fades out.
/// @param opacity Live fade in [0, 1] applied to backdrop, panel and footer.
/// @param ready True once the dialog is fully opened and clear to react.
/// @param prompt Borrowed copy and button layout; NULL is a no-op.
/// @return Which footer action completed this frame, or NONE.
mano_dialog_action_t
mano_dialog_prompt_draw(const mano_frame_t *frame, float opacity, bool ready,
                        const mano_dialog_prompt_t *prompt);

#endif // MANO_GAME_UI_DIALOG_PROMPT_H
