#ifndef MANO_ENGINE_UI_FRAME_TYPES_H
#define MANO_ENGINE_UI_FRAME_TYPES_H

#include "manotete/engine/ui/focus_state_types.h"
#include "manotete/engine/ui/frame_metrics_types.h"
#include "manotete/engine/ui/pointer_input_types.h"
#include "manotete/engine/ui/types.h"

/// The collected triangles of one frame; owned by the UI context.
typedef struct mano_draw_list mano_draw_list_t;

/// The glyph atlas and layout cache that paints text; owned by the UI context.
typedef struct mano_text_engine mano_text_engine_t;

/// The GPU renderer the UI submits through; owned by the application.
typedef struct mano_renderer mano_renderer_t;

/// The render targets a frame draws through; only the frame and its surface
/// painter read the draw list and text engine directly.
typedef struct mano_render_targets {
    mano_renderer_t *gpu;
    mano_draw_list_t *draw;
    mano_text_engine_t *text;
} mano_render_targets_t;

/// Everything a frame resets from the platform input queue.
typedef struct mano_frame_begin {
    mano_metrics_values_t metrics;
    mano_pointer_values_t pointer;
    mano_focus_flags_t focus;
    mano_widget_id_t touch_capture;
} mano_frame_begin_t;

#endif // MANO_ENGINE_UI_FRAME_TYPES_H
