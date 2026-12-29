#ifndef MANO_ENGINE_UI_PROGRESS_DRAW_TYPES_H
#define MANO_ENGINE_UI_PROGRESS_DRAW_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/types.h"

/// The look of a progress bar, so the loading splash and the generic widget
/// paint the same track, fill and percentage label. A caller fills it from
/// `mano_progress_bar_style_default` and overrides what it cares
/// about, because C has no default arguments.
typedef struct mano_progress_bar_style {
    mano_corners_t radius;

    /// The empty track behind the fill.
    mano_color_t track;

    /// The outline framing the track.
    mano_color_t border;

    /// The filled part of the track.
    mano_color_t fill;

    /// The percentage label drawn inside the track.
    mano_color_t text;

    /// Inset of the percentage label; the line height shrinks by twice this.
    float label_inset;

    /// The narrowest fill that still reads as a rounded nub.
    float fill_floor;

    /// Fades the whole bar; a bar outside a fade leaves this at one.
    float opacity;

    /// The percentage label the caller already formatted, so a screen whose
    /// label comes from its locale keeps that text. An empty pair derives the
    /// label from the fraction instead.
    const char *percent_text;

    size_t percent_text_size;

    bool round_percent;
} mano_progress_bar_style_t;

#endif // MANO_ENGINE_UI_PROGRESS_DRAW_TYPES_H
