#include "manotete/game/ui/preset_name_list.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/game/ui/screen.h"

#define PRESETS_SIDE_BUTTON_EXTRA 8.0F

mano_rect_t mano_preset_name_list_draw_buttons(
    mano_frame_t *frame, const mano_preset_list_t *presets,
    size_t selected_index, mano_rect_t content, float body_bottom, bool ready,
    float alpha, const mano_preset_name_actions_t *actions) {
    const size_t count = presets != NULL ? presets->count : 0;
    const bool at_capacity = count >= MANO_MAX_PRESETS;

    const char *add_label =
        mano_locale_tr(mano_locale_instance(), "presetsAdd", 10);

    const size_t add_size = add_label != NULL ? strlen(add_label) : 0;

    const mano_button_metrics_t metrics = {MANO_THEME_BODY_SIZE, 14.0F,
                                           MANO_ROW_HEIGHT};

    const float add_width =
        mano_screen_button_width(frame, add_label, add_size, metrics) +
        PRESETS_SIDE_BUTTON_EXTRA;

    const mano_button_style_t add_style = {
        false, false, at_capacity || !ready, 0, MANO_TEXT_ALIGN_CENTER,
        alpha, 1.0F,
    };

    const mano_rect_t add_box = {content.x, content.y, add_width,
                                 MANO_ROW_HEIGHT};

    if (mano_button_widget_button(mano_frame_buttons(frame),
                                  mano_widget_key("presets-add", 11), add_box,
                                  add_label, add_size, &add_style) &&
        actions != NULL && actions->add != NULL) {
        actions->add(actions->user);
    }

    const char *delete_label =
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12);

    const size_t delete_size = delete_label != NULL ? strlen(delete_label) : 0;

    const float delete_width =
        mano_screen_button_width(frame, delete_label, delete_size, metrics) +
        PRESETS_SIDE_BUTTON_EXTRA;

    const mano_rect_t delete_box = {
        content.x,
        body_bottom - MANO_ROW_HEIGHT,
        delete_width,
        MANO_ROW_HEIGHT,
    };

    const mano_button_style_t delete_style = {
        false, false, count == 0 || !ready, 0, MANO_TEXT_ALIGN_CENTER,
        alpha, 1.0F,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("presets-delete", 14),
            delete_box, delete_label, delete_size, &delete_style) &&
        selected_index < count && actions != NULL && actions->remove != NULL) {
        actions->remove(actions->user, selected_index);
    }

    return delete_box;
}

bool mano_preset_name_list_draw_row(mano_frame_t *frame, mano_rect_t row,
                                    size_t index, const char *name,
                                    size_t name_size, bool selected,
                                    float alpha, bool ready) {
    const mano_widget_id_t row_id =
        mano_widget_key_index("preset-row", 10, index);

    mano_widget_state_t *state = mano_frame_state(frame, row_id);
    const bool hot = ready && mano_frame_hot(frame, row);

    const float select = mano_widget_approach_select(
        frame, state, selected && ready, MANO_HOVER_SPEED);

    mano_frame_approach(
        frame, &state->hover,
        (mano_anim_glide_t){hot ? 1.0F : 0.0F, MANO_HOVER_SPEED});

    if (select > 0.0F) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), row,
            mano_color_scaled_alpha(mano_theme_selected, alpha * select));
    }

    if (state->hover > 0.0F) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), row,
            mano_color_scaled_alpha(mano_theme_control_hover,
                                    alpha * state->hover));
    }

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);
    bool pressed = false;

    if (hot && buttons.pressed && mano_focus_state_pressed_id(focus) == 0) {
        mano_focus_state_set_pressed_id(focus, row_id);
    }

    if (buttons.released && mano_focus_state_pressed_id(focus) == row_id) {
        mano_focus_state_set_pressed_id(focus, 0);
        pressed = hot;
    }

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_push_clip(draw, row);

    const mano_color_t tint = mano_color_scaled_alpha(
        mano_color_mix(mano_theme_body_text, mano_theme_body_text_hover,
                       fmaxf(select, state->hover)),
        alpha);

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, tint, MANO_TEXT_ALIGN_LEFT,
                             row.h, MANO_FONT_FACE_BODY);

    const mano_rect_t text_box = {
        row.x + MANO_PRESET_LIST_INSET,
        row.y,
        fmaxf(0.0F, row.w - (MANO_PRESET_LIST_INSET * 2.0F)),
        row.h,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), text_box, name,
                                   name_size, &style);

    mano_draw_list_pop_clip(draw);
    return pressed;
}
