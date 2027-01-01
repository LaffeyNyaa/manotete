#ifndef MANO_GAME_UI_SCRIPT_EDIT_CHROME_DROPDOWN_H
#define MANO_GAME_UI_SCRIPT_EDIT_CHROME_DROPDOWN_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/script_edit_chrome.h"

/// Draws the chrome's own dropdown skin around the shared animated panel.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param id Widget identifier carrying pressed state across frames.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param options Labels the panel offers; NULL with zero count produces none.
/// @param shown Label the trigger displays.
/// @param count Number of options the panel offers.
/// @param selected Selected option index.
/// @param open Whether the panel is expanded.
/// @param alpha Clamped alpha in 0 to 1.
/// @param on_pick Applies the picked index, or NULL.
/// @param user Opaque context handed to `on_pick`.
/// @param enabled True when the control accepts input.
/// @param centered True to center the label and use the centered insets.
/// @param insets Text and arrow insets the skin keeps.
/// @param panel_area Receives the animated panel box, or NULL.
void mano_script_chrome_dropdown_draw(
    const mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_text_list_t *options, const char *shown, size_t count,
    int selected, bool *open, float alpha, mano_script_pick_fn on_pick,
    const void *user, bool enabled, bool centered,
    mano_script_dropdown_insets_t insets, mano_rect_t *panel_area);

#endif // MANO_GAME_UI_SCRIPT_EDIT_CHROME_DROPDOWN_H
