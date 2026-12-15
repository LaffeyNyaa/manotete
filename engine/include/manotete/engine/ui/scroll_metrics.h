#ifndef MANOTETE_ENGINE_UI_SCROLL_METRICS_H
#define MANOTETE_ENGINE_UI_SCROLL_METRICS_H

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
class draw_list;
}

namespace manotete::engine::ui::widget_detail {
inline constexpr float scrollbar_width = 10.0F;
inline constexpr float scrollbar_bar = 4.0F;
inline constexpr float scrollbar_minimum = 24.0F;

/** The engine draws its scroll bar inside the region it scrolls, so a view that
    scrolls keeps this much clear on its right for the text and the columns that
    must not slide under the bar. A content that honors it (see
    `scroll_content_width`) never sits under the bar, so the touch hit band must
    not reach inward past it either. */
inline constexpr float scroll_gutter = 10.0F;

/** The total width of the touch hit band. A finger gets this much at the
    region's right edge because the drawn thumb is only `scrollbar_bar` wide and
    a fingertip lands beside it more often than on it; a mouse keeps the narrow
    band over the bar itself. */
inline constexpr float scrollbar_touch_width = 24.0F;

/** How far past the region's right edge the touch band reaches. The band spans
    `scrollbar_touch_width` dp in total, and it only reaches inward as far as
    `scrollbar_width` so content that already cleared the gutter is never stolen
    from a press; the remaining reach spills outward, keeping a thumb held
   against the screen edge findable. */
inline constexpr float scrollbar_touch_overhang = 14.0F;

/** The geometry every vertical scrollbar shares: how far its view can scroll,
    where its track sits and how tall its thumb is. */
struct scroll_metrics {
    float maximum = 0.0F;

    /** The region the bar scrolls, kept so the touch band is measured from its
        edge instead of guessing where the bar sits inside it. */
    rect view;

    rect track;
    float bar_height = 0.0F;
    float range = 0.0F;
};

/** Whether a `view` showing `content_height` dp of content overflows and so
    needs to scroll. */
bool scrolls(const rect &view, float content_height);

/** The gutter a view reserves on its right for its scrollbar: `scroll_gutter`
    once the content overflows and nothing otherwise, so a list that fits keeps
    its full width and one that scrolls keeps its text clear of the bar. */
float scroll_gutter_for(const rect &view, float content_height);

/** The width a scrolling view's content may paint into: the view minus its
    gutter, never below zero. */
float scroll_content_width(const rect &view, float content_height);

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

/** What a scrollbar paints with: where its region is scrolled to, how faint it
    is, and how far toward its hover and drag tints the thumb has eased, bundled
    so a caller can never hand the fade to the offset slot. `hover` and `drag`
    are the eased shares (not raw flags) so the thumb color glides. */
struct scrollbar_paint {
    float offset = 0.0F;
    float alpha = 1.0F;
    float hover = 0.0F;
    float drag = 0.0F;
};

/** Paints the track and thumb of a vertical scrollbar at its shared geometry
    and colors so a generic scroll region and the text area's own bar never
    drift apart; `paint` carries the offset, the fade and the eased hover and
    drag shares that pick the thumb color. */
void paint_scrollbar(draw_list &draw, const scroll_metrics &metrics,
                     const scrollbar_paint &paint);
} // namespace manotete::engine::ui::widget_detail

#endif // MANOTETE_ENGINE_UI_SCROLL_METRICS_H
