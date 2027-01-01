#include "manotete/game/ui/play_timeline_meter.h"

#include <math.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

mano_color_t mano_play_timeline_meter_color(const mano_frame_t *frame,
                                            bool dragging) {
    const mano_widget_id_t timeline_id = mano_widget_key("play-timeline", 13U);
    mano_widget_state_t *timeline = mano_frame_state(frame, timeline_id);

    // The seek latch is the bar's pressed state, so its blue lifts toward the
    // hover step through the widget's own glide instead of swapping on the
    // frame the grab begins.
    if (timeline != NULL) {
        timeline->press = mano_anim_approach(
            timeline->press,
            (mano_anim_glide_t){
                .target = dragging ? 1.0F : 0.0F,
                .speed = MANO_PRESS_SPEED,
            },
            mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
    }

    const float press = timeline != NULL ? timeline->press : 0.0F;

    return mano_color_mix(mano_theme_blue, mano_theme_blue_hover,
                          fminf(fmaxf(press, 0.0F), 1.0F));
}

void mano_play_timeline_meter_fill(const mano_frame_t *frame, mano_rect_t bar,
                                   float fraction, mano_color_t meter) {
    if (fraction <= 0.0F) {
        return;
    }

    mano_draw_list_fill_rounded(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        (mano_rect_t){
            .x = bar.x,
            .y = bar.y,
            .w = fmaxf(2.0F, bar.w * fraction),
            .h = bar.h,
        },
        meter, mano_uniform_corners(4.0F));
}
