#ifndef MANOTETE_ENGINE_UI_SURFACES_H
#define MANOTETE_ENGINE_UI_SURFACES_H

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// The flat colours and the corner radius of a panel: its fill and the 1dp
/// border framing it. Bundled because a fill and a border handed over as two
/// adjacent colours can silently trade places and paint a framed fill with a
/// coloured frame.
struct panel_look {
    color face;
    color line;

    /// Panels share one radius by default; a notice or a modal frame that
    /// rounds like a card overrides it instead of re-deriving the pair.
    float radius = theme::panel_radius;
};

/// The box an image of `aspect` fills inside `content` without being cropped,
/// snapped to whole dp so a contained image never lands on a fractional edge.
/// A non-positive aspect leaves the box untouched.
[[nodiscard]] rect contain_rect(const rect &content, float aspect);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SURFACES_H
