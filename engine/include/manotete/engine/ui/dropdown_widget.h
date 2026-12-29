#ifndef MANO_ENGINE_UI_DROPDOWN_WIDGET_H
#define MANO_ENGINE_UI_DROPDOWN_WIDGET_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/dropdown_widget_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Dropdown value buttons, option panels and their hit testing. The handle is
/// opaque and belongs to the frame that owns it.
typedef struct mano_dropdown_widget mano_dropdown_widget_t;

/// The per-frame input and painting state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Creates the dropdown widget bound to `frame` and `painter`, which must
/// outlive it.
/// @return The new widget, or NULL when it cannot be allocated.
mano_dropdown_widget_t *
mano_dropdown_widget_create(mano_frame_t *frame,
                            mano_surface_painter_t *painter);

/// Releases `widget`; NULL is a no-op.
void mano_dropdown_widget_destroy(mano_dropdown_widget_t *widget);

/// Draws the value button of a dropdown and toggles its open flag.
/// @param label Value text shown in the box; a NULL `label` draws none.
/// @param open Open flag: read, flipped on a click, and written back.
/// @param enabled False paints it dimmed and stops its hover and press.
/// @param opacity Opacity of the whole button, clamped to [0, 1].
/// @return True on the frame the press completes inside `box`.
bool mano_dropdown_widget_button(mano_dropdown_widget_t *widget,
                                 mano_widget_id_t id, mano_rect_t box,
                                 const char *label, size_t label_size,
                                 bool *open, bool enabled, float opacity);

/// Draws the option panel of a dropdown below its value button.
/// @param options Borrowed option list; a NULL list with a non-zero
/// `option_count` draws none.
/// @param reveal Fades and slides the panel in from 0 (closed) to 1 (open).
/// @param opacity Fades the panel with the chrome around it.
/// @param has_current Whether `current` names the selected option at all.
/// @param current Selected option index, meaningful only with `has_current`.
/// @param appear True on the frame the panel opens, so a row never inherits the
/// hover animation of the option that sat at its index before.
void mano_dropdown_widget_panel(mano_dropdown_widget_t *widget,
                                mano_widget_id_t id, mano_rect_t value_box,
                                const mano_dropdown_option_t *options,
                                size_t option_count, float reveal,
                                float opacity, bool has_current, size_t current,
                                bool appear);

/// Runs the option panel's hit testing while the screen is drawn, so the picked
/// index reaches the screen with its widget state still valid.
/// @param option_count Number of options the panel shows.
/// @return Picked option index, or -1 while nothing was picked.
int mano_dropdown_widget_panel_pick(mano_dropdown_widget_t *widget,
                                    mano_widget_id_t id, mano_rect_t value_box,
                                    size_t option_count);

/// The area the option panel of a dropdown takes; callers that block or dismiss
/// it need the same box the panel is drawn in, slide included.
mano_rect_t mano_dropdown_widget_panel_box(const mano_dropdown_widget_t *widget,
                                           mano_rect_t value_box,
                                           size_t option_count, float reveal);

#endif // MANO_ENGINE_UI_DROPDOWN_WIDGET_H
