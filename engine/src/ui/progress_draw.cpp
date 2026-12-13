#include "manotete/engine/ui/progress_draw.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::widget_detail {
void draw_progress_bar(draw_list &draw, text_engine &text, const rect &box,
                       float fraction, const progress_bar_style &style) {
    const float amount = std::clamp(fraction, 0.0f, 1.0f);
    const float opacity = std::clamp(style.opacity, 0.0f, 1.0f);

    draw.fill_rounded(box, style.track.scaled_alpha(opacity), style.radius);

    draw.stroke(box, style.border.scaled_alpha(opacity), style.radius,
                theme::stroke);

    if (amount > 0.0f) {
        const float width = std::max(style.fill_floor, box.w * amount);

        draw.fill_gradient({.x = box.x, .y = box.y, .w = width, .h = box.h},
                           style.fill_top.scaled_alpha(opacity),
                           style.fill_bottom.scaled_alpha(opacity),
                           style.radius);
    }

    std::string percent;
    std::string_view caption = style.percent_text;

    if (caption.empty()) {
        const float scaled = amount * 100.0f;

        percent = std::to_string(style.round_percent
                                     ? static_cast<int>(std::lround(scaled))
                                     : static_cast<int>(scaled)) +
                  '%';

        caption = percent;
    }

    text_style label = make_text_style(14, style.text.scaled_alpha(opacity),
                                       text_align::Center);

    label.line_height = box.h - (style.label_inset * 2.0f);
    text.draw(draw, caption, box.inset(style.label_inset), label);
}
} // namespace manotete::engine::ui::widget_detail
