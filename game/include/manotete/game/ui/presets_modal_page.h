#ifndef MANO_GAME_UI_PRESETS_MODAL_PAGE_H
#define MANO_GAME_UI_PRESETS_MODAL_PAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/ui/presets_modal_page_types.h"

/// Width of the presets modal, fixed so its two columns never change share.
#define MANO_PRESETS_PANEL_WIDTH 760.0F

/// Share of the modal body taken by the name list.
#define MANO_PRESETS_LIST_SHARE 0.34F

/// Gap between the name list and the detail pane.
#define MANO_PRESETS_COLUMN_GAP 20.0F

/// Preferred and minimum line counts of the speech editor.
#define MANO_PRESETS_SPEECH_LINES 8U

#define MANO_PRESETS_SPEECH_MIN_LINES 3U

/// Gap between the dialog content edge and the modal body.
#define MANO_PRESETS_BODY_GAP 14.0F

/// Keeps the selected preset inside the list.
void mano_presets_modal_page_clamp_index(const mano_preset_list_t *presets,
                                         size_t *selected_index);

/// Measures the modal from the fonts the current bake provides.
mano_presets_modal_metrics_t
mano_presets_modal_page_measure_modal(mano_frame_t *frame, float ceiling);

/// Draws the name list and the detail pane of the selected preset.
void mano_presets_modal_page_draw_body(
    mano_frame_t *frame, const mano_preset_list_t *presets,
    size_t *selected_index, mano_rect_t content, float body_top,
    float body_bottom, float alpha, bool ready, bool detail_room,
    const mano_presets_modal_callbacks_t *callbacks);

/// Draws the optional error message and Confirm/Cancel footer.
mano_presets_modal_action_t
mano_presets_modal_page_draw_footer(mano_frame_t *frame, const char *message,
                                    size_t message_size, mano_rect_t content,
                                    const mano_preset_footer_place_t *place,
                                    float alpha, bool ready);

#endif // MANO_GAME_UI_PRESETS_MODAL_PAGE_H
