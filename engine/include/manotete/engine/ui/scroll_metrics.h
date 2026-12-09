#pragma once

#include <algorithm>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::widget_detail {

inline constexpr float scrollbar_width = 10.0f;
inline constexpr float scrollbar_bar = 4.0f;
inline constexpr float scrollbar_minimum = 24.0f;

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
inline scroll_metrics scroll_metrics_for(const rect &view,
                                         float content_height) {
    scroll_metrics metrics;

    metrics.maximum = std::max(0.0f, content_height - view.h);

    metrics.track = {view.right() - scrollbar_width + 3.0f, view.y + 2.0f,
                     scrollbar_bar, view.h - 4.0f};

    metrics.bar_height =
        std::max(scrollbar_minimum,
                 metrics.track.h * (view.h / std::max(content_height, 1.0f)));

    metrics.range = std::max(metrics.track.h - metrics.bar_height, 0.0f);

    return metrics;
}

/** The scroll target a pointer dragging the thumb at `pointer_y` reports. */
inline float scroll_metrics_drag_target(const scroll_metrics &metrics,
                                        float pointer_y) {
    const float local = pointer_y - metrics.track.y - metrics.bar_height * 0.5f;

    return std::clamp(local / metrics.range, 0.0f, 1.0f) * metrics.maximum;
}

/** The thumb's top edge for a view scrolled to `offset`. */
inline float scroll_metrics_bar_y(const scroll_metrics &metrics, float offset) {
    const float position =
        metrics.maximum > 0.0f ? offset / metrics.maximum : 0.0f;

    return metrics.track.y + position * metrics.range;
}

} // namespace manotete::engine::ui::widget_detail
