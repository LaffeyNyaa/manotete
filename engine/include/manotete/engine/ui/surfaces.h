#ifndef MANO_ENGINE_UI_SURFACES_H
#define MANO_ENGINE_UI_SURFACES_H

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

/// The flat colours and the corner radius of a panel: its fill and the 1dp
/// border framing it. Bundled because a fill and a border handed over as two
/// adjacent colours can silently trade places and paint a framed fill with a
/// coloured frame.
typedef struct mano_panel_look {
    mano_color_t face;
    mano_color_t line;

    /// Panels share one radius by default; a notice or a modal frame that
    /// rounds like a card overrides it instead of re-deriving the pair. C has
    /// no default arguments, so every caller spells the radius.
    float radius;
} mano_panel_look_t;

/// The box an image of `aspect` fills inside `content` without being cropped,
/// snapped to whole dp so a contained image never lands on a fractional edge.
/// A non-positive aspect leaves the box untouched.
/// @param content Box the image is fitted into.
/// @param aspect Image width divided by its height.
/// @return The contained, centered box in dp.
mano_rect_t mano_contain_rect(mano_rect_t content, float aspect);

#endif // MANO_ENGINE_UI_SURFACES_H
