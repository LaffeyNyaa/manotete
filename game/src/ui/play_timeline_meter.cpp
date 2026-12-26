#include "manotete/game/ui/play_timeline_meter.h"

#include <algorithm>

#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::widget_id;
using engine::ui::widget_key;
} // namespace

engine::ui::color play_timeline_meter::color(frame &frame, bool dragging) {
    const widget_id timeline_id = widget_key("play-timeline");
    engine::ui::widget_state &timeline = frame.state(timeline_id);

    // The seek latch is the bar's pressed state, so its blue lifts toward the
    // hover step through the widget's own glide instead of swapping on the
    // frame the grab begins.
    frame.approach(timeline.press,
                   engine::ui::glide{
                       .target = dragging ? 1.0F : 0.0F,
                       .speed = engine::ui::widget_detail::press_speed,
                   });

    return engine::ui::mix(engine::ui::theme::blue,
                           engine::ui::theme::blue_hover,
                           std::clamp(timeline.press, 0.0F, 1.0F));
}

void play_timeline_meter::fill(frame &frame, const rect &bar, float fraction,
                               const engine::ui::color &meter) {
    if (fraction <= 0.0F) {
        return;
    }

    frame.surfaces().draw().fill_rounded(
        {
            .x = bar.x,
            .y = bar.y,
            .w = std::max(2.0F, bar.w * fraction),
            .h = bar.h,
        },
        meter, engine::ui::uniform_corners(4.0F));
}
} // namespace manotete::game::ui::detail
