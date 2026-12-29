#ifndef MANO_ENGINE_UI_LAYOUT_ENGINE_H
#define MANO_ENGINE_UI_LAYOUT_ENGINE_H

#include <stddef.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Layout geometry and the clip-stack depth of open scroll regions. The handle
/// is opaque and owned by the frame.
typedef struct mano_layout_engine mano_layout_engine_t;

/// @return An engine with no open scroll region, or NULL when it cannot be
/// allocated.
mano_layout_engine_t *mano_layout_engine_create(void);

/// Releases `engine`; NULL is a no-op.
void mano_layout_engine_destroy(mano_layout_engine_t *engine);

/// Pushes `box` as the draw list's clip and counts the open region.
void mano_layout_engine_begin_scroll(mano_layout_engine_t *engine,
                                     mano_draw_list_t *target, mano_rect_t box);

/// Pops one clip only while a region is open, so a region that returned early
/// cannot leave every later region clipped.
void mano_layout_engine_end_scroll(mano_layout_engine_t *engine,
                                   mano_draw_list_t *target);

/// Forgets every open region without touching the draw list, as a frame start
/// does.
void mano_layout_engine_reset_depth(mano_layout_engine_t *engine);

/// @return How many scroll regions are open.
int mano_layout_engine_scroll_depth(const mano_layout_engine_t *engine);

/// The box a floating panel asks for inside the frame's viewport.
mano_rect_t mano_layout_engine_panel_box(const mano_frame_metrics_t *metrics,
                                         mano_panel_request_t request);

/// The box of a dropdown option panel below (or, near the bottom, above) its
/// value button.
mano_rect_t
mano_layout_engine_dropdown_panel_box(const mano_frame_metrics_t *metrics,
                                      mano_rect_t value_box,
                                      size_t option_count, float reveal);

#endif // MANO_ENGINE_UI_LAYOUT_ENGINE_H
