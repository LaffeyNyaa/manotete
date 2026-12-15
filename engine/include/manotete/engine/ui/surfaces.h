#ifndef MANOTETE_ENGINE_UI_SURFACES_H
#define MANOTETE_ENGINE_UI_SURFACES_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/** The flat colours and the corner radius of a panel: its fill and the 1dp
    border framing it. Bundled because a fill and a border handed over as two
    adjacent colours can silently trade places and paint a framed fill with a
    coloured frame. */
struct panel_look {
    color face;
    color line;

    /** Panels share one radius by default; a notice or a modal frame that
        rounds like a card overrides it instead of re-deriving the pair. */
    float radius = theme::panel_radius;
};

/** Paints a rounded panel: a flat fill framed by a 1dp border, both faded by
    `opacity`. The engine had no ordinary panel primitive, so every screen
    re-derived the same fill_rounded + stroke pair by hand; this is the one
    place that geometry lives. */
void panel_surface(frame_state &frame, const rect &box, const panel_look &look,
                   float opacity = 1.0F);

/** Draws a 1dp horizontal rule starting at `at` and running `length` wide,
    faded by `opacity`. */
void divider_h(frame_state &frame, const point &at, float length,
               const color &line, float opacity = 1.0F);

/** The box an image of `aspect` fills inside `content` without being cropped,
    snapped to whole dp so a contained image never lands on a fractional edge.
    A non-positive aspect leaves the box untouched. */
rect contain_rect(const rect &content, float aspect);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SURFACES_H
