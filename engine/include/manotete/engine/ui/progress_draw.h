#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::widget_detail {

/** The look of a progress bar, so the loading splash and the generic widget
    paint the same track, fill and percentage label. */
struct progress_bar_style {
    corners radius;
    color track;
    color border;
    color fill_top;
    color fill_bottom;
    color text;

    /** Inset of the percentage label; the line height shrinks by twice this. */
    float label_inset = 0.0f;

    /** The narrowest fill that still reads as a rounded nub. */
    float fill_floor = 0.0f;

    bool round_percent = true;
};

/** Paints a track filled to `fraction` with a percentage centred inside it. */
inline void draw_progress_bar(draw_list &draw, text_engine &text,
                              const rect &box, float fraction,
                              const progress_bar_style &style) {
    const float amount = std::clamp(fraction, 0.0f, 1.0f);

    draw.fill_rounded(box, style.track, style.radius);
    draw.stroke(box, style.border, style.radius, theme::stroke);

    if (amount > 0.0f) {
        const float width = std::max(style.fill_floor, box.w * amount);

        draw.fill_gradient({box.x, box.y, width, box.h}, style.fill_top,
                           style.fill_bottom, style.radius);
    }

    char percent[16] = {};
    const float scaled = amount * 100.0f;

    std::snprintf(percent, sizeof(percent), "%d%%",
                  style.round_percent ? static_cast<int>(std::lround(scaled))
                                      : static_cast<int>(scaled));

    text_style label = make_text_style(14, style.text, text_align::Center);

    label.line_height = box.h - style.label_inset * 2.0f;
    text.draw(draw, percent, box.inset(style.label_inset), label);
}

} // namespace manotete::engine::ui::widget_detail
