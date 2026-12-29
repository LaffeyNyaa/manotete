#ifndef MANO_ENGINE_UI_SCROLL_METRICS_H
#define MANO_ENGINE_UI_SCROLL_METRICS_H

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/scroll_metrics_types.h"

/// Total width of the scrollbar gutter a scrolling surface reserves.
#define MANO_SCROLLBAR_WIDTH 10.0F

/// Width the thumb paints with.
#define MANO_SCROLLBAR_BAR 4.0F

/// Shortest thumb the geometry ever produces, so a long list still reads.
#define MANO_SCROLLBAR_MINIMUM 24.0F

/// The engine draws its scroll bar inside the region it scrolls, so a view that
/// scrolls keeps this much clear on its right for the text and the columns that
/// must not slide under the bar. A content that honors it (see
/// `mano_scroll_content_width`) never sits under the bar, so the
/// touch hit band must not reach inward past it either.
#define MANO_SCROLL_GUTTER 10.0F

/// The total width of the touch hit band. A finger gets this much at the
/// region's right edge because the drawn thumb is only
/// `MANO_SCROLLBAR_BAR` wide and a fingertip lands beside it more
/// often than on it; a mouse keeps the narrow band over the bar itself.
#define MANO_SCROLLBAR_TOUCH_WIDTH 24.0F

/// How far past the region's right edge the touch band reaches. The band spans
/// `MANO_SCROLLBAR_TOUCH_WIDTH` dp in total, and it only reaches
/// inward as far as `MANO_SCROLLBAR_WIDTH` so content that
/// already cleared the gutter is never stolen from a press; the remaining reach
/// spills outward, keeping a thumb held against the screen edge findable.
#define MANO_SCROLLBAR_TOUCH_OVERHANG 14.0F

/// @param view View box in dp.
/// @param content_height Content height in dp.
/// @return True when `view` overflows and must scroll.
bool mano_scrolls(mano_rect_t view, float content_height);

/// The gutter a view reserves on its right for its scrollbar: the shared gutter
/// once the content overflows and nothing otherwise, so a list that fits keeps
/// its full width and one that scrolls keeps its text clear of the bar.
float mano_scroll_gutter_for(mano_rect_t view, float content_height);

/// @return View width minus the gutter, never below zero.
float mano_scroll_content_width(mano_rect_t view, float content_height);

/// Computes the scrollbar of a `view` showing `content_height` dp of content.
mano_scroll_metrics_t mano_scroll_metrics_for(mano_rect_t view,
                                              float content_height);

/// The rectangle a press must land in to grab this scrollbar. A mouse keeps the
/// narrow band it always had while a finger gets the wider band, because the
/// drawn thumb is a few dp wide and a fingertip lands beside it more often than
/// on it.
/// @param metrics Bar geometry to measure the band of.
/// @param touch Whether to use the wider finger hit band.
mano_rect_t mano_scrollbar_hit_rect(mano_scroll_metrics_t metrics, bool touch);

/// The scroll offset whose thumb top edge sits at `bar_top`. A drag hands in
/// the pointer minus the grip it caught the thumb with, so the thumb follows
/// the finger from wherever it was grabbed.
float mano_scroll_metrics_drag_target(mano_scroll_metrics_t metrics,
                                      float bar_top);

/// @return Y coordinate of the thumb's top edge at `offset`.
float mano_scroll_metrics_bar_y(mano_scroll_metrics_t metrics, float offset);

/// Paints the track and thumb of a vertical scrollbar at its shared geometry
/// and colors, so a generic scroll region and the text area's own bar never
/// drift apart; `paint` carries the offset, the fade and the eased hover and
/// drag shares that pick the thumb color.
/// @param draw Draw list the bar is recorded into.
/// @param metrics Bar geometry to paint.
/// @param paint Offset, opacity and eased hover and drag shares.
void mano_scrollbar_painter_paint_scrollbar(mano_draw_list_t *draw,
                                            mano_scroll_metrics_t metrics,
                                            mano_scrollbar_paint_t paint);

#endif // MANO_ENGINE_UI_SCROLL_METRICS_H
