#ifndef MANO_GAME_UI_DROPDOWN_HELPERS_H
#define MANO_GAME_UI_DROPDOWN_HELPERS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/form.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_panel_block mano_panel_block_t;

/// Keeps a stored selection inside the option range, resetting it to the
/// first option when it does not fit.
void mano_dropdown_clamp_selected(mano_dropdown_state_t *state, size_t count);

/// Draws the value button of a dropdown field.
void mano_dropdown_field_value(mano_frame_t *frame, mano_widget_id_t id,
                               mano_rect_t value_box, const char *shown,
                               size_t shown_size, mano_dropdown_state_t *state,
                               bool enabled, float opacity);

/// Shared open animation and hit handling of a dropdown's option panel.
/// @param before_panel Optional hook run before the panel queues; returning
/// false skips the panel phase this frame.
/// @param user Borrowed context handed to `before_panel`.
/// @return Picked option index, or -1 while nothing was picked.
int mano_dropdown_animate(mano_frame_t *frame, mano_widget_id_t id,
                          mano_rect_t value_box, const char *const *options,
                          size_t count, mano_dropdown_state_t *state,
                          mano_dropdown_before_panel_fn before_panel,
                          void *user, float opacity);

/// Draws the whole dropdown field: the value button, the input cover and the
/// queued option panel. `options` may be NULL when `look.shown` supplies the
/// button label and the panel options are built on visible frames.
void mano_dropdown_field(mano_frame_t *frame, mano_widget_id_t id,
                         mano_rect_t value_box, const char *const *options,
                         size_t count, mano_dropdown_state_t *state,
                         mano_dropdown_pick_fn on_pick, void *pick_user,
                         mano_panel_block_t *covered,
                         mano_dropdown_look_t look);

#endif // MANO_GAME_UI_DROPDOWN_HELPERS_H
