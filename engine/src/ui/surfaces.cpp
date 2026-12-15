#include "manotete/engine/ui/surfaces.h"

#include <algorithm>
#include <cmath>

#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
void panel_surface(frame_state &frame, const rect &box, const panel_look &look,
                   float opacity) {
    const corners radius = uniform_corners(look.radius);

    frame.draw->fill_rounded(box, look.face.scaled_alpha(opacity), radius);

    frame.draw->stroke(box, look.line.scaled_alpha(opacity), radius,
                       theme::stroke);
}

void divider_h(frame_state &frame, const point &at, float length,
               const color &line, float opacity) {
    frame.draw->fill(
        {
            .x = at.x,
            .y = at.y,
            .w = length,
            .h = theme::stroke,
        },
        line.scaled_alpha(opacity));
}

rect contain_rect(const rect &content, float aspect) {
    if (aspect <= 0.0F) {
        return content;
    }

    float width = content.w;
    float height = content.w / aspect;

    if (height > content.h) {
        height = content.h;
        width = content.h * aspect;
    }

    width = std::max(1.0F, std::floor(width));
    height = std::max(1.0F, std::floor(height));

    return {
        .x = content.x + ((content.w - width) * 0.5F),
        .y = content.y + ((content.h - height) * 0.5F),
        .w = width,
        .h = height,
    };
}
} // namespace manotete::engine::ui
