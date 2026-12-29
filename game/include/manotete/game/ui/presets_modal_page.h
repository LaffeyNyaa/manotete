#ifndef MANO_GAME_UI_PRESETS_MODAL_PAGE_H
#define MANO_GAME_UI_PRESETS_MODAL_PAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/data/model_types.h"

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

/// The heights the presets modal's body is laid out from.
typedef struct mano_presets_modal_metrics {
    float line;
    float height;
    float detail_min;
} mano_presets_modal_metrics_t;

/// Where the footer sits and where its optional message line sits above it.
typedef struct mano_preset_footer_place {
    float top;
    float message_top;
    float line;
} mano_preset_footer_place_t;

/// Which footer button completed the presets modal.
typedef enum mano_presets_modal_action {
    MANO_PRESETS_MODAL_ACTION_NONE = 0,
    MANO_PRESETS_MODAL_ACTION_CONFIRM,
    MANO_PRESETS_MODAL_ACTION_CANCEL
} mano_presets_modal_action_t;

/// Callbacks wiring the modal body to the character editor's detail panes.
typedef struct mano_presets_modal_callbacks {
    void (*draw_names)(void *user, mano_frame_t *frame,
                       const mano_preset_list_t *presets,
                       size_t *selected_index, mano_rect_t list_area,
                       float body_bottom, bool ready, float alpha);

    void (*draw_detail)(void *user, mano_frame_t *frame,
                        const mano_preset_list_t *presets,
                        size_t selected_index, mano_rect_t pane,
                        float body_bottom, bool ready, float alpha);

    void (*sync_preview)(void *user, size_t selected_index, bool ready);
    void *user;
} mano_presets_modal_callbacks_t;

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
