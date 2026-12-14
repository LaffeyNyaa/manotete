#include "manotete/engine/ui/scroll_metrics.h"

#include <algorithm>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui::widget_detail {
bool scrolls(const rect &view, float content_height) {
    return content_height > view.h;
}

float scroll_gutter_for(const rect &view, float content_height) {
    return scrolls(view, content_height) ? scroll_gutter : 0.0f;
}

float scroll_content_width(const rect &view, float content_height) {
    return std::max(0.0f, view.w - scroll_gutter_for(view, content_height));
}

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
    // A finger's band reaches inward no further than the gutter so content that
    // cleared the bar is never stolen, and outward so a thumb held at the
    // screen edge stays grabbable; a mouse keeps the narrow band over the
    // painted bar.
    const float inner =
        touch ? metrics.view.right() - scrollbar_width : metrics.track.x - 3.0f;

    const float outer = touch ? metrics.view.right() + scrollbar_touch_overhang
                              : metrics.view.right();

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

void paint_scrollbar(draw_list &draw, const scroll_metrics &metrics,
                     const scrollbar_paint &paint) {
    const rect track = metrics.track;

    const rect bar{
        .x = track.x,
        .y = scroll_metrics_bar_y(metrics, paint.offset),
        .w = scrollbar_bar,
        .h = std::min(metrics.bar_height, track.h),
    };

    color bar_color = theme::scroll_bar;

    if (paint.dragging) {
        bar_color = theme::accent_press;
    } else if (paint.hot) {
        bar_color = theme::accent;
    }

    draw.fill_rounded(track, theme::scroll_track.scaled_alpha(paint.alpha),
                      uniform_corners(scrollbar_bar * 0.5f));

    draw.fill_rounded(bar, bar_color.scaled_alpha(paint.alpha),
                      uniform_corners(scrollbar_bar * 0.5f));
}
} // namespace manotete::engine::ui::widget_detail
