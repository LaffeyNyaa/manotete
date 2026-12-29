#ifndef MANO_ENGINE_UI_SCROLL_WIDGET_H
#define MANO_ENGINE_UI_SCROLL_WIDGET_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/scroll_metrics_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Scrolling regions, their scrollbars and the wheel and pan input that drives
/// both scroll regions and dropdown panels. The handle is opaque and belongs to
/// the frame that owns it.
typedef struct mano_scroll_widget mano_scroll_widget_t;

/// The per-frame input and painting state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Creates the scroll widget bound to `frame` and `painter`, which must outlive
/// it.
/// @return The new widget, or NULL when it cannot be allocated.
mano_scroll_widget_t *
mano_scroll_widget_create(mano_frame_t *frame, mano_surface_painter_t *painter);

/// Releases `widget`; NULL is a no-op.
void mano_scroll_widget_destroy(mano_scroll_widget_t *widget);

/// Clips the contents of a scrolling region and scrolls it with the wheel.
/// Call it and `mano_scroll_widget_area_end` in one scope with no
/// early return between them: the first pushes a clip and counts it, and only
/// the second pops it.
/// @param box Region the content is clipped to.
/// @param content_height Height of the content inside `box`.
/// @return Offset the content is painted at.
float mano_scroll_widget_area(mano_scroll_widget_t *widget, mano_widget_id_t id,
                              mano_rect_t box, float content_height);

/// Ends a scrolling region and draws its scroll bar.
/// @param view Content height and the offset this frame's paint used.
/// @param opacity Fades the bar with the panel around it.
void mano_scroll_widget_area_end(mano_scroll_widget_t *widget,
                                 mano_widget_id_t id, mano_rect_t box,
                                 mano_scroll_view_t view, float opacity);

/// Returns a scroll region to its top: clears both the wheel target and the
/// eased offset, which is also safe while its thumb is grabbed.
void mano_scroll_widget_reset(mano_scroll_widget_t *widget,
                              mano_widget_id_t id);

/// Clears a text widget's editing state so a freshly bound value never inherits
/// the previous one's caret, selection or scroll position.
void mano_scroll_widget_text_reset(mano_scroll_widget_t *widget,
                                   mano_widget_id_t id);

/// Moves a region so `item`, drawn this frame already, is fully visible. It
/// jumps straight to the goal with no easing, so a reveal lands in one frame.
/// @param view Region box the item must fit inside.
/// @param content_height Height of the content inside `view`.
/// @param item Item rect as drawn this frame, with the scroll offset applied.
void mano_scroll_widget_reveal(mano_scroll_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t view,
                               float content_height, mano_rect_t item);

/// Advances one scrollable surface and returns the offset it paints.
/// @param area Box the surface occupies.
/// @param metrics Bar geometry of that surface.
/// @param scope Whether the surface is a region or a popup panel.
/// @return Offset the surface should paint at this frame.
float mano_scroll_widget_update_scroll(mano_scroll_widget_t *widget,
                                       mano_widget_id_t id, mano_rect_t area,
                                       mano_scroll_metrics_t metrics,
                                       mano_scroll_scope_t scope);

/// Eases the thumb's hover and drag tints and paints the surface's bar.
/// @param enabled False leaves the bar painted but refuses the pointer.
void mano_scroll_widget_draw_scrollbar(mano_scroll_widget_t *widget,
                                       mano_widget_state_t *state,
                                       mano_scroll_metrics_t metrics,
                                       mano_scrollbar_view_t view,
                                       bool enabled);

#endif // MANO_ENGINE_UI_SCROLL_WIDGET_H
