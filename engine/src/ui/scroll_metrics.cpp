#include "manotete/engine/ui/scroll_metrics.h"

#include <algorithm>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui::widget_detail {
namespace {
/// Thumb steps above the resting theme::scroll_bar: a hovered or grabbed bar
/// brightens one neutral level further, so the bar never borrows an emphasis
/// color from the controls it scrolls.
const color scroll_bar_hover = rgb(0x565D6E);

const color scroll_bar_drag = rgb(0x6B7385);
} // namespace

bool scrolls(const rect &view, float content_height) {
    return content_height > view.h;
}

float scroll_gutter_for(const rect &view, float content_height) {
    return scrolls(view, content_height) ? scroll_gutter : 0.0F;
}

float scroll_content_width(const rect &view, float content_height) {
    return std::max(0.0F, view.w - scroll_gutter_for(view, content_height));
}

float scroll_metrics_drag_target(const scroll_metrics &metrics, float bar_top) {
    const float local = bar_top - metrics.track.y;
    return std::clamp(local / metrics.range, 0.0F, 1.0F) * metrics.maximum;
}

float scroll_metrics_bar_y(const scroll_metrics &metrics, float offset) {
    const float position =
        metrics.maximum > 0.0F ? offset / metrics.maximum : 0.0F;

    return metrics.track.y + (position * metrics.range);
}

scroll_metrics scroll_metrics_for(const rect &view, float content_height) {
    scroll_metrics metrics;

    metrics.maximum = std::max(0.0F, content_height - view.h);
    metrics.view = view;

    metrics.track = {
        .x = view.right() - scrollbar_width + 3.0F,
        .y = view.y + 2.0F,
        .w = scrollbar_bar,
        .h = view.h - 4.0F,
    };

    metrics.bar_height =
        std::max(scrollbar_minimum,
                 metrics.track.h * (view.h / std::max(content_height, 1.0F)));

    metrics.range = std::max(metrics.track.h - metrics.bar_height, 0.0F);

    return metrics;
}

rect scrollbar_hit_rect(const scroll_metrics &metrics, bool touch) {
    // A finger's band reaches inward no further than the gutter so content that
    // cleared the bar is never stolen, and outward so a thumb held at the
    // screen edge stays grabbable; a mouse keeps the narrow band over the
    // painted bar.
    const float inner =
        touch ? metrics.view.right() - scrollbar_width : metrics.track.x - 3.0F;

    const float outer = touch ? metrics.view.right() + scrollbar_touch_overhang
                              : metrics.view.right();

    return {
        .x = inner,
        .y = metrics.track.y,
        .w = std::max(0.0F, outer - inner),
        .h = metrics.track.h,
    };
}

void scrollbar_painter::paint_scrollbar(draw_list &draw,
                                        const scroll_metrics &metrics,
                                        const scrollbar_paint &paint) {
    const rect track = metrics.track;

    const rect bar{
        .x = track.x,
        .y = scroll_metrics_bar_y(metrics, paint.offset),
        .w = scrollbar_bar,
        .h = std::min(metrics.bar_height, track.h),
    };

    const float hover = std::clamp(paint.hover, 0.0F, 1.0F);
    const float drag = std::clamp(paint.drag, 0.0F, 1.0F);

    const color bar_color = mix(mix(theme::scroll_bar, scroll_bar_hover, hover),
                                scroll_bar_drag, drag);

    draw.fill_rounded(track, theme::scroll_track.scaled_alpha(paint.alpha),
                      uniform_corners(scrollbar_bar * 0.5F));

    draw.fill_rounded(bar, bar_color.scaled_alpha(paint.alpha),
                      uniform_corners(scrollbar_bar * 0.5F));
}
} // namespace manotete::engine::ui::widget_detail
