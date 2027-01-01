#include "manotete/game/ui/play_script_list_row.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/play_shared.h"

#define MANO_PLAY_SCRIPT_STATUS_SIZE 15

bool mano_play_script_list_row_draw(const mano_frame_t *frame,
                                    mano_widget_id_t id, mano_rect_t box,
                                    mano_play_script_row_texts_t texts,
                                    bool enabled, bool selected,
                                    float opacity) {
    const char *name = texts.name != NULL ? texts.name : "";
    const char *status = texts.status != NULL ? texts.status : "";

    const bool pressed =
        mano_play_row_face(frame, id, box, enabled, selected, opacity);

    const mano_widget_state_t *state = mano_frame_state(frame, id);
    const float blend = state != NULL ? state->select : 0.0F;

    const mano_color_t name_tint = mano_color_scaled_alpha(
        mano_color_mix(mano_theme_body_text, mano_theme_body_text_hover, blend),
        opacity);

    const mano_color_t status_tint = mano_color_scaled_alpha(
        mano_color_mix(mano_theme_secondary, mano_theme_body_text, blend),
        opacity);

    const mano_text_style_t name_style = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE, name_tint, MANO_TEXT_ALIGN_LEFT,
        MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_text_style_t status_style = mano_make_text_style(
        MANO_PLAY_SCRIPT_STATUS_SIZE, status_tint, MANO_TEXT_ALIGN_RIGHT,
        MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const float status_width =
        fminf(box.w * 0.42F,
              mano_text_engine_measure(
                  mano_surface_painter_text(mano_frame_surfaces(frame)), status,
                  texts.status_size, &status_style));

    const float padding = MANO_THEME_STROKE + 12.0F;

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)), draw, name,
        texts.name_size,
        (mano_rect_t){
            .x = box.x + padding,
            .y = box.y,
            .w = fmaxf(0.0F, box.w - (padding * 2.0F) - status_width),
            .h = box.h,
        },
        &name_style);

    mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)), draw, status,
        texts.status_size,
        (mano_rect_t){
            .x = mano_rect_right(box) - padding - status_width,
            .y = box.y,
            .w = status_width,
            .h = box.h,
        },
        &status_style);

    return pressed;
}
