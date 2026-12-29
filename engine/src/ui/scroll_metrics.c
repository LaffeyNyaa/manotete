#include "manotete/engine/ui/scroll_metrics.h"

#include <stddef.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

static const mano_color_t SCROLL_BAR_HOVER = {0x56, 0x5D, 0x6E, 0xFF};

static const mano_color_t SCROLL_BAR_DRAG = {0x6B, 0x73, 0x85, 0xFF};

bool mano_scrolls(mano_rect_t view, float content_height) {
    return content_height > view.h;
}

float mano_scroll_gutter_for(mano_rect_t view, float content_height) {
    return mano_scrolls(view, content_height) ? MANO_SCROLL_GUTTER : 0.0F;
}

float mano_scroll_content_width(mano_rect_t view, float content_height) {
    const float width = view.w - mano_scroll_gutter_for(view, content_height);
    return width > 0.0F ? width : 0.0F;
}

float mano_scroll_metrics_drag_target(mano_scroll_metrics_t metrics,
                                      float bar_top) {
    const float local = bar_top - metrics.track.y;

    float share = local / metrics.range;

    if (share < 0.0F) {
        share = 0.0F;
    } else if (share > 1.0F) {
        share = 1.0F;
    }

    return share * metrics.maximum;
}

float mano_scroll_metrics_bar_y(mano_scroll_metrics_t metrics, float offset) {
    const float position =
        metrics.maximum > 0.0F ? offset / metrics.maximum : 0.0F;

    return metrics.track.y + (position * metrics.range);
}

mano_scroll_metrics_t mano_scroll_metrics_for(mano_rect_t view,
                                              float content_height) {
    mano_scroll_metrics_t metrics = {
        0.0F, {0.0F, 0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F, 0.0F}, 0.0F, 0.0F};

    const float overflow = content_height - view.h;

    metrics.maximum = overflow > 0.0F ? overflow : 0.0F;
    metrics.view = view;

    metrics.track.x = view.x + view.w - MANO_SCROLLBAR_WIDTH + 3.0F;
    metrics.track.y = view.y + 2.0F;
    metrics.track.w = MANO_SCROLLBAR_BAR;
    metrics.track.h = view.h - 4.0F;

    // A zero content height would divide by zero; one is the smallest content
    // that still overflows nothing, so the thumb then fills the whole track.
    const float scaled =
        metrics.track.h *
        (view.h / (content_height > 1.0F ? content_height : 1.0F));

    metrics.bar_height =
        scaled > MANO_SCROLLBAR_MINIMUM ? scaled : MANO_SCROLLBAR_MINIMUM;

    const float range = metrics.track.h - metrics.bar_height;

    metrics.range = range > 0.0F ? range : 0.0F;

    return metrics;
}

mano_rect_t mano_scrollbar_hit_rect(mano_scroll_metrics_t metrics, bool touch) {
    // A finger's band reaches inward no further than the gutter so content that
    // cleared the bar is never stolen, and outward so a thumb held at the
    // screen edge stays grabbable; a mouse keeps the narrow band over the
    // painted bar.
    const float right = metrics.view.x + metrics.view.w;

    const float inner =
        touch ? right - MANO_SCROLLBAR_WIDTH : metrics.track.x - 3.0F;

    const float outer = touch ? right + MANO_SCROLLBAR_TOUCH_OVERHANG : right;

    mano_rect_t hit = {inner, metrics.track.y, outer - inner, metrics.track.h};

    if (hit.w < 0.0F) {
        hit.w = 0.0F;
    }

    return hit;
}

void mano_scrollbar_painter_paint_scrollbar(mano_draw_list_t *draw,
                                            mano_scroll_metrics_t metrics,
                                            mano_scrollbar_paint_t paint) {
    const mano_rect_t track = metrics.track;

    mano_rect_t bar = {
        track.x,
        mano_scroll_metrics_bar_y(metrics, paint.offset),
        MANO_SCROLLBAR_BAR,
        metrics.bar_height < track.h ? metrics.bar_height : track.h,
    };

    float hover = paint.hover;

    if (hover < 0.0F) {
        hover = 0.0F;
    } else if (hover > 1.0F) {
        hover = 1.0F;
    }

    float drag = paint.drag;

    if (drag < 0.0F) {
        drag = 0.0F;
    } else if (drag > 1.0F) {
        drag = 1.0F;
    }

    const mano_color_t hovered =
        mano_color_mix(mano_theme_scroll_bar, SCROLL_BAR_HOVER, hover);

    const mano_color_t bar_color =
        mano_color_mix(hovered, SCROLL_BAR_DRAG, drag);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_SCROLLBAR_BAR * 0.5F);

    mano_draw_list_fill_rounded(
        draw, track,
        mano_color_scaled_alpha(mano_theme_scroll_track, paint.alpha), radius);

    mano_draw_list_fill_rounded(
        draw, bar, mano_color_scaled_alpha(bar_color, paint.alpha), radius);
}
