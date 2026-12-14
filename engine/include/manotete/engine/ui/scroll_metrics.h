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

/** The geometry every vertical scrollbar shares: how far its view can scroll,
    where its track sits and how tall its thumb is. */
struct scroll_metrics {
    float maximum = 0.0f;
    rect track;
    float bar_height = 0.0f;
    float range = 0.0f;
};

/** Computes the scrollbar of a `view` showing `content_height` dp of content.
 */
scroll_metrics scroll_metrics_for(const rect &view, float content_height);

/** The scroll target a pointer dragging the thumb at `pointer_y` reports. */
float scroll_metrics_drag_target(const scroll_metrics &metrics,
                                 float pointer_y);

/** The thumb's top edge for a view scrolled to `offset`. */
float scroll_metrics_bar_y(const scroll_metrics &metrics, float offset);
} // namespace manotete::engine::ui::widget_detail

#endif // MANOTETE_ENGINE_UI_SCROLL_METRICS_H
