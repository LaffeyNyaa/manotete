#include <algorithm>

#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

void progress_bar(frame_state &frame, const rect &box, float fraction) {
    progress_bar_style style;
    style.radius = uniform_corners(box.h * 0.5F);
    style.track = theme::selected;
    style.border = theme::border;
    style.fill = theme::blue;
    style.text = theme::body_text;
    style.label_inset = theme::stroke;
    style.fill_floor = style.radius.top_left;

    draw_progress_bar(*frame.draw, *frame.text, box, fraction, style);
}

void modal_backdrop(frame_state &frame, float opacity) {
    frame.draw->fill(frame.viewport,
                     theme::dim.scaled_alpha(std::clamp(opacity, 0.0F, 1.0F)));
}
} // namespace manotete::engine::ui
