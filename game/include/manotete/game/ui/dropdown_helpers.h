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

/// Writes an explicit open flag and selection into `state`, clamping the
/// selection into `count` options: a negative index or an out-of-range one
/// selects the first option, and an empty list clears both the selection and
/// the open flag. A screen keeps one `mano_dropdown_state_t` and syncs it
/// against its own fields instead of mirroring open and selected separately.
void mano_dropdown_state_sync(mano_dropdown_state_t *state, bool open,
                              int selected, size_t count);

/// @return The selected option index, or -1 when nothing is selected.
int mano_dropdown_state_index(const mano_dropdown_state_t *state);

/// Draws the value button of a dropdown field.
void mano_dropdown_field_value(const mano_frame_t *frame, mano_widget_id_t id,
                               mano_rect_t value_box, const char *shown,
                               size_t shown_size,
                               const mano_dropdown_state_t *state, bool enabled,
                               float opacity);

/// Shared open animation and hit handling of a dropdown's option panel.
/// @param before_panel Optional hook run before the panel queues; returning
/// false skips the panel phase this frame.
/// @param user Borrowed context handed to `before_panel`.
/// @return Picked option index, or -1 while nothing was picked.
int mano_dropdown_animate(const mano_frame_t *frame, mano_widget_id_t id,
                          mano_rect_t value_box, const char *const *options,
                          size_t count, mano_dropdown_state_t *state,
                          mano_dropdown_before_panel_fn before_panel,
                          const void *user, float opacity);

/// Draws one whole dropdown field: the value button, the optional input cover
/// while the panel overlaps the pointer, the deferred option panel with its
/// outside-click close that consumes the press, the open animation and the
/// pick callback. Every dropdown entry point funnels into this one.
void mano_dropdown_field_draw(const mano_frame_t *frame,
                              const mano_dropdown_field_spec_t *spec);

/// Draws the whole dropdown field: the value button, the input cover and the
/// queued option panel. `options` may be NULL when `look.shown` supplies the
/// button label and the panel options are built on visible frames.
/// Compatibility wrapper over `mano_dropdown_field_draw`.
void mano_dropdown_field(const mano_frame_t *frame, mano_widget_id_t id,
                         mano_rect_t value_box, const char *const *options,
                         size_t count, mano_dropdown_state_t *state,
                         mano_dropdown_pick_fn on_pick, void *pick_user,
                         mano_panel_block_t *covered,
                         mano_dropdown_look_t look);

#endif // MANO_GAME_UI_DROPDOWN_HELPERS_H
