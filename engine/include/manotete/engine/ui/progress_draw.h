#ifndef MANOTETE_ENGINE_UI_PROGRESS_DRAW_H
#define MANOTETE_ENGINE_UI_PROGRESS_DRAW_H

#include <string_view>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::widget_detail {
/// The look of a progress bar, so the loading splash and the generic widget
/// paint the same track, fill and percentage label.
struct progress_bar_style {
    corners radius;
    color track;
    color border;
    color fill;
    color text;

    /// Inset of the percentage label; the line height shrinks by twice this.
    float label_inset = 0.0F;

    /// The narrowest fill that still reads as a rounded nub.
    float fill_floor = 0.0F;

    /// Fades the whole bar; a bar outside a fade leaves this at one.
    float opacity = 1.0F;

    /// The percentage label the caller already formatted, so a screen whose
    /// label comes from its locale keeps that text; empty derives it here.
    std::string_view percent_text;

    bool round_percent = true;
};

/// Paints the shared progress bar used by the loading splash and widgets.
class progress_draw {
  public:
    /// Paints a track filled to `fraction` with a percentage centred inside it.
    /// @throws std::bad_alloc when a container or string grows.
    static void draw_progress_bar(draw_list &draw, text_engine &text,
                                  const rect &box, float fraction,
                                  const progress_bar_style &style);
};
} // namespace manotete::engine::ui::widget_detail

#endif // MANOTETE_ENGINE_UI_PROGRESS_DRAW_H
