#ifndef MANO_GAME_UI_PRESETS_MODAL_PAGE_TYPES_H
#define MANO_GAME_UI_PRESETS_MODAL_PAGE_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/data/model_types.h"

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

#endif // MANO_GAME_UI_PRESETS_MODAL_PAGE_TYPES_H
