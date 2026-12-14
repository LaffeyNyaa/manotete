#include "manotete/engine/ui/scroll_metrics.h"

#include <algorithm>

namespace manotete::engine::ui::widget_detail {
scroll_metrics scroll_metrics_for(const rect &view, float content_height) {
    scroll_metrics metrics;

    metrics.maximum = std::max(0.0f, content_height - view.h);
    metrics.view = view;

    metrics.track = {
        .x = view.right() - scrollbar_width + 3.0f,
        .y = view.y + 2.0f,
        .w = scrollbar_bar,
        .h = view.h - 4.0f,
    };

    metrics.bar_height =
        std::max(scrollbar_minimum,
                 metrics.track.h * (view.h / std::max(content_height, 1.0f)));

    metrics.range = std::max(metrics.track.h - metrics.bar_height, 0.0f);

    return metrics;
}

rect scrollbar_hit_rect(const scroll_metrics &metrics, bool touch) {
    const float outer = touch ? metrics.view.right() + scrollbar_touch_overhang
                              : metrics.view.right();

    const float inner =
        touch ? outer - scrollbar_touch_width : metrics.track.x - 3.0f;

    return {
        .x = inner,
        .y = metrics.track.y,
        .w = std::max(0.0f, outer - inner),
        .h = metrics.track.h,
    };
}

float scroll_metrics_drag_target(const scroll_metrics &metrics, float bar_top) {
    const float local = bar_top - metrics.track.y;
    return std::clamp(local / metrics.range, 0.0f, 1.0f) * metrics.maximum;
}

float scroll_metrics_bar_y(const scroll_metrics &metrics, float offset) {
    const float position =
        metrics.maximum > 0.0f ? offset / metrics.maximum : 0.0f;

    return metrics.track.y + (position * metrics.range);
}
} // namespace manotete::engine::ui::widget_detail
