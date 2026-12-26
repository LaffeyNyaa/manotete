#ifndef MANOTETE_ENGINE_UI_SCROLL_METRICS_TYPES_H
#define MANOTETE_ENGINE_UI_SCROLL_METRICS_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::widget_detail {
/// The geometry every vertical scrollbar shares: how far its view can scroll,
/// where its track sits and how tall its thumb is.
struct scroll_metrics {
    float maximum = 0.0F;

    /// The region the bar scrolls, kept so the touch band is measured from its
    /// edge instead of guessing where the bar sits inside it.
    rect view;

    rect track;
    float bar_height = 0.0F;
    float range = 0.0F;
};

/// What a scrollbar paints with: where its region is scrolled to, how faint it
/// is, and how far toward its hover and drag tints the thumb has eased, bundled
/// so a caller can never hand the fade to the offset slot. `hover` and `drag`
/// are the eased shares (not raw flags) so the thumb color glides.
struct scrollbar_paint {
    float offset = 0.0F;
    float alpha = 1.0F;
    float hover = 0.0F;
    float drag = 0.0F;
};
} // namespace manotete::engine::ui::widget_detail

#endif // MANOTETE_ENGINE_UI_SCROLL_METRICS_TYPES_H
