#ifndef MANO_ENGINE_UI_SCROLL_METRICS_TYPES_H
#define MANO_ENGINE_UI_SCROLL_METRICS_TYPES_H

#include "manotete/engine/ui/rect.h"

/// The geometry every vertical scrollbar shares: how far its view can scroll,
/// where its track sits and how tall its thumb is.
typedef struct mano_scroll_metrics {
    float maximum;

    /// The region the bar scrolls, kept so the touch band is measured from its
    /// edge instead of guessing where the bar sits inside it.
    mano_rect_t view;

    mano_rect_t track;
    float bar_height;
    float range;
} mano_scroll_metrics_t;

/// What a scrollbar paints with: where its region is scrolled to, how faint it
/// is, and how far toward its hover and drag tints the thumb has eased, bundled
/// so a caller can never hand the fade to the offset slot. `hover` and `drag`
/// are the eased shares, not raw flags, so the thumb color glides.
typedef struct mano_scrollbar_paint {
    float offset;
    float alpha;
    float hover;
    float drag;
} mano_scrollbar_paint_t;

#endif // MANO_ENGINE_UI_SCROLL_METRICS_TYPES_H
