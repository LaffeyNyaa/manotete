#ifndef MANOTETE_ENGINE_UI_FRAME_TYPES_H
#define MANOTETE_ENGINE_UI_FRAME_TYPES_H

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/focus_state_types.h"
#include "manotete/engine/ui/frame_metrics_types.h"
#include "manotete/engine/ui/pointer_input_types.h"

namespace manotete::engine::ui {
class draw_list;
class text_engine;

/// The render targets a frame draws through; only `frame::attach` and
/// `surface_painter` read the draw list and text engine directly.
struct render_targets {
    gpu::renderer *gpu = nullptr;
    draw_list *draw = nullptr;
    text_engine *text = nullptr;
};

/// Everything a frame resets from the platform input queue.
struct frame_begin {
    metrics_values metrics;
    pointer_values pointer;
    focus_flags focus;
    widget_id touch_capture = 0;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FRAME_TYPES_H
