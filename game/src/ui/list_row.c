#include "manotete/game/ui/list_row.h"

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

mano_row_paint_t mano_list_row_paint(const mano_frame_t *frame,
                                     mano_widget_id_t id, mano_rect_t box,
                                     mano_row_look_t look, float opacity) {
    mano_widget_state_t *widget = mano_frame_state(frame, id);

    const bool pressed =
        mano_widget_pressable(frame, id, box, widget, look.enabled);

    const float blend = mano_widget_approach_select(
        frame, widget, look.selected && look.enabled, MANO_HOVER_SPEED);

    const mano_state_shares_t shares = {
        .hover = widget->hover,
        .select = blend,
        .press = widget->press,
    };

    const mano_color_t face = mano_widget_face_color(
        (mano_face_steps_t){
            .rest = mano_theme_control,
            .hover = mano_theme_control_hover,
            .lit = mano_theme_selected,
            .press = mano_theme_control_press,
        },
        shares);

    const mano_color_t line = mano_widget_face_color(
        (mano_face_steps_t){
            .rest = mano_theme_border,
            .hover = mano_theme_border_hover,
            .lit = mano_theme_border_strong,
            .press = mano_theme_border_press,
        },
        shares);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, box,
                                mano_color_scaled_alpha(face, opacity), radius);

    mano_draw_list_stroke(draw, box, mano_color_scaled_alpha(line, opacity),
                          radius, MANO_THEME_STROKE);

    return (mano_row_paint_t){.pressed = pressed, .blend = blend};
}
