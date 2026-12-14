#ifndef MANOTETE_ENGINE_UI_SCROLL_METRICS_H
#define MANOTETE_ENGINE_UI_SCROLL_METRICS_H

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::widget_detail {
inline constexpr float scrollbar_width = 10.0f;
inline constexpr float scrollbar_bar = 4.0f;
inline constexpr float scrollbar_minimum = 24.0f;

/** The engine draws its scroll bar inside the region it scrolls, so a view that
    scrolls keeps this much clear on its right for the text and the columns that
    must not slide under the bar. */
inline constexpr float scroll_gutter = 10.0f;

/** How far a finger may be from the drawn thumb and still grab it. The bar
    itself is only `scrollbar_bar` wide, which a mouse points at precisely and a
    thumb cannot, so the touch band reaches this wide at the region's right
    edge. */
inline constexpr float scrollbar_touch_width = 24.0f;

/** How far past the region's right edge the touch band reaches, so a thumb held
    against the edge of the screen still finds the bar. */
inline constexpr float scrollbar_touch_overhang = 2.0f;

/** The geometry every vertical scrollbar shares: how far its view can scroll,
    where its track sits and how tall its thumb is. */
struct scroll_metrics {
    float maximum = 0.0f;

    /** The region the bar scrolls, kept so the touch band is measured from its
        edge instead of guessing where the bar sits inside it. */
    rect view;

    rect track;
    float bar_height = 0.0f;
    float range = 0.0f;
};

/** Computes the scrollbar of a `view` showing `content_height` dp of content.
 */
scroll_metrics scroll_metrics_for(const rect &view, float content_height);

/** The rectangle a press must land in to grab this scrollbar. A mouse keeps the
    narrow band it always had while a finger gets `scrollbar_touch_width`,
    because the drawn thumb is a few dp wide and a fingertip lands beside it
    more often than on it. */
rect scrollbar_hit_rect(const scroll_metrics &metrics, bool touch);

/** The scroll offset whose thumb top edge sits at `bar_top`. A drag hands in
    the pointer minus the grip it caught the thumb with, so the thumb follows
    the finger from wherever it was grabbed. */
float scroll_metrics_drag_target(const scroll_metrics &metrics, float bar_top);

/** The thumb's top edge for a view scrolled to `offset`. */
float scroll_metrics_bar_y(const scroll_metrics &metrics, float offset);
} // namespace manotete::engine::ui::widget_detail

#endif // MANOTETE_ENGINE_UI_SCROLL_METRICS_H
