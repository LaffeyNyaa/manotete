#include "manotete/engine/ui/dropdown_widget.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_dropdown_widget {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
};

// One option row of the panel, shared by the paint pass and the hit test so a
// click always lands on the row the player sees.
static const float ITEM_HEIGHT = 38.0F;

// Inset of an option label inside its row.
static const float ROW_PADDING_X = 12.0F;

// Gap between the value box's right edge and the arrow mark.
static const float ARROW_MARGIN = 40.0F;

static const float ARROW_WIDTH = 30.0F;

// U+25BC BLACK DOWN-POINTING TRIANGLE, the open indicator a common font block
// covers, so no obscure symbol reaches the atlas.
static const char DROPDOWN_ARROW[] = "\xE2\x96\xBC";

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

static float clamp_between(float value, float minimum, float maximum) {
    if (value < minimum) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

static float maximum_of(float value, float floor_value) {
    return value > floor_value ? value : floor_value;
}

typedef struct visible_rows {
    size_t begin;
    size_t end;
} visible_rows;

typedef struct dropdown_fade {
    float reveal;
    float opacity;
} dropdown_fade;

typedef struct dropdown_view {
    mano_rect_t panel;
    mano_rect_t inner;
    mano_scroll_metrics_t metrics;
    float alpha;
    float offset;
    float row_width;
} dropdown_view;

typedef struct dropdown_row_geometry {
    mano_rect_t row;
    mano_rect_t visible_row;
    mano_corners_t highlight_radius;
    bool painted;
} dropdown_row_geometry;

typedef struct dropdown_row_context {
    mano_rect_t inner;
    visible_rows rows;
    float offset;
    float row_width;
    float corner;
} dropdown_row_context;

static visible_rows visible_row_range(size_t option_count, float offset,
                                      float height) {
    visible_rows range = {0, 0};

    const size_t first = (size_t)(offset / ITEM_HEIGHT);

    range.begin = option_count < first ? option_count : first;

    const float last = maximum_of(offset + height, 0.0F) / ITEM_HEIGHT;

    // Rounding up before the cast keeps the row the panel's bottom edge cuts
    // through, so a half-visible row is still painted.
    const size_t end = (size_t)(last + 0.999F);

    range.end = option_count < end ? option_count : end;

    return range;
}

static dropdown_row_geometry
dropdown_row_box(const dropdown_row_context *context, size_t index) {
    dropdown_row_geometry geometry;

    geometry.row = (mano_rect_t){
        .x = context->inner.x,
        .y = context->inner.y - context->offset + ((float)index * ITEM_HEIGHT),
        .w = context->row_width,
        .h = ITEM_HEIGHT,
    };

    geometry.painted = mano_rect_bottom(geometry.row) > context->inner.y &&
                       geometry.row.y < mano_rect_bottom(context->inner);

    geometry.visible_row =
        geometry.painted
            ? mano_rect_intersect(geometry.row, context->inner)
            : (mano_rect_t){.x = 0.0F, .y = 0.0F, .w = 0.0F, .h = 0.0F};

    // The first and last visible rows take the panel's radius, so no square
    // corner shows where the highlight meets the rounded panel edge.
    geometry.highlight_radius = (mano_corners_t){
        .top_left = index == context->rows.begin ? context->corner : 0.0F,
        .top_right = index == context->rows.begin ? context->corner : 0.0F,
        .bottom_right =
            index + 1U == context->rows.end ? context->corner : 0.0F,
        .bottom_left = index + 1U == context->rows.end ? context->corner : 0.0F,
    };

    return geometry;
}

static void paint_dropdown_row(mano_dropdown_widget_t *widget,
                               mano_widget_id_t item_id,
                               const dropdown_row_geometry *geometry,
                               const mano_dropdown_option_t *option,
                               float alpha, bool hot, bool current_row,
                               bool appear) {
    mano_widget_state_t *item_state = mano_frame_state(widget->frame, item_id);

    if (appear) {
        item_state->hover = 0.0F;
    }

    mano_widget_approach_hover(widget->frame, item_state, hot);

    const bool held =
        hot &&
        mano_pointer_input_buttons(mano_frame_pointer(widget->frame)).down &&
        mano_focus_state_pressed_id(mano_frame_focus(widget->frame)) == item_id;

    // Card press feedback is used here on purpose: a panel row eases slower
    // than an ordinary control so the held highlight reads as part of the
    // panel.
    mano_frame_approach(widget->frame, &item_state->press,
                        (mano_anim_glide_t){
                            .target = held ? 1.0F : 0.0F,
                            .speed = MANO_CARD_PRESS_SPEED,
                        });

    if (!geometry->painted) {
        return;
    }

    const float blend = mano_widget_approach_select(
        widget->frame, item_state, current_row, MANO_HOVER_SPEED);

    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    if (blend > 0.004F) {
        mano_draw_list_fill_rounded(
            draw, geometry->visible_row,
            mano_color_scaled_alpha(
                mano_color_scaled_alpha(mano_theme_selected, blend), alpha),
            geometry->highlight_radius);

        mano_draw_list_stroke(
            draw, geometry->visible_row,
            mano_color_scaled_alpha(
                mano_color_scaled_alpha(mano_theme_border_strong, blend),
                alpha),
            geometry->highlight_radius, MANO_THEME_STROKE);
    }

    if (item_state->hover > 0.004F) {
        const mano_color_t highlight =
            mano_color_mix(mano_theme_control_hover, mano_theme_control_press,
                           item_state->press);

        mano_draw_list_fill_rounded(
            draw, geometry->visible_row,
            mano_color_scaled_alpha(
                mano_color_scaled_alpha(highlight, item_state->hover), alpha),
            geometry->highlight_radius);
    }

    if (option->text == NULL || option->size == 0) {
        return;
    }

    const float lit = blend > item_state->hover ? blend : item_state->hover;

    const mano_rect_t label =
        mano_rect_inset(geometry->row, (mano_edge_insets_t){
                                           .left = ROW_PADDING_X,
                                           .top = 0.0F,
                                           .right = ROW_PADDING_X,
                                           .bottom = 0.0F,
                                       });

    mano_surface_painter_label_centered(
        widget->painter, label, option->text, option->size,
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_color_mix(mano_theme_body_text,
                                               mano_theme_body_text_hover, lit),
                                alpha));
}

static dropdown_view measure_dropdown(mano_dropdown_widget_t *widget,
                                      mano_widget_id_t id,
                                      mano_rect_t value_box,
                                      size_t option_count, dropdown_fade fade) {
    const float shown = clamp_unit(fade.reveal);
    const float tone = clamp_unit(fade.opacity);

    const mano_rect_t panel = mano_layout_engine_dropdown_panel_box(
        mano_frame_metrics_of_const(widget->frame), value_box, option_count,
        shown);

    const mano_rect_t inner = mano_rect_inset(
        panel, (mano_edge_insets_t){.left = MANO_THEME_STROKE,
                                    .top = MANO_THEME_STROKE,
                                    .right = MANO_THEME_STROKE,
                                    .bottom = MANO_THEME_STROKE});

    const float content = (float)option_count * ITEM_HEIGHT;

    const mano_scroll_metrics_t metrics =
        mano_scroll_metrics_for(inner, content);

    const float offset = mano_scroll_widget_update_scroll(
        mano_frame_scrolling(widget->frame), id, panel, metrics,
        MANO_SCROLL_SCOPE_POPUP);

    return (dropdown_view){
        .panel = panel,
        .inner = inner,
        .metrics = metrics,
        .alpha = shown * tone,
        .offset = offset,
        .row_width = mano_scroll_content_width(inner, content),
    };
}

static void paint_dropdown_bar(mano_dropdown_widget_t *widget,
                               mano_widget_id_t id, const dropdown_view *view) {
    if (view->metrics.maximum <= 0.0F) {
        return;
    }

    mano_scroll_widget_draw_scrollbar(mano_frame_scrolling(widget->frame),
                                      mano_frame_state(widget->frame, id),
                                      view->metrics,
                                      (mano_scrollbar_view_t){
                                          .offset = view->offset,
                                          .alpha = view->alpha,
                                      },
                                      true);
}

mano_dropdown_widget_t *
mano_dropdown_widget_create(mano_frame_t *frame,
                            mano_surface_painter_t *painter) {
    if (frame == NULL || painter == NULL) {
        return NULL;
    }

    mano_dropdown_widget_t *widget = malloc(sizeof(*widget));

    if (widget == NULL) {
        return NULL;
    }

    widget->frame = frame;
    widget->painter = painter;

    return widget;
}

void mano_dropdown_widget_destroy(mano_dropdown_widget_t *widget) {
    free(widget);
}

bool mano_dropdown_widget_button(mano_dropdown_widget_t *widget,
                                 mano_widget_id_t id, mano_rect_t box,
                                 const char *label, size_t label_size,
                                 bool *open, bool enabled, float opacity) {
    if (open == NULL) {
        return false;
    }

    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    const bool activated =
        mano_widget_pressable(widget->frame, id, box, state, enabled);

    const float alpha = clamp_unit(opacity);

    if (activated) {
        *open = !*open;
    }

    const float on = clamp_unit(state->enabled);

    mano_color_t face = mano_widget_with_state(
        mano_theme_control, mano_theme_control_hover, mano_theme_control_press,
        state->hover, state->press);

    mano_color_t line = mano_widget_with_state(
        mano_theme_border, mano_theme_border_hover, mano_theme_border_press,
        state->hover, state->press);

    mano_color_t text = mano_color_mix(
        mano_theme_body_text, mano_theme_body_text_hover, state->hover);

    const float opened = mano_widget_approach_select(widget->frame, state,
                                                     *open, MANO_HOVER_SPEED);

    face = mano_color_mix(face, mano_theme_control_hover, opened);

    line = mano_color_mix(line, mano_theme_border_strong, opened);

    face = mano_color_mix(mano_theme_control_disabled, face, on);

    line = mano_color_mix(mano_theme_border_disabled, line, on);

    text = mano_color_mix(mano_theme_disabled_text, text, on);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    mano_draw_list_fill_rounded(draw, box, mano_color_scaled_alpha(face, alpha),
                                radius);

    mano_draw_list_stroke(draw, box, mano_color_scaled_alpha(line, alpha),
                          radius, MANO_THEME_STROKE);

    if (label != NULL && label_size > 0) {
        const mano_rect_t inner =
            mano_rect_inset(box, (mano_edge_insets_t){
                                     .left = MANO_THEME_STROKE,
                                     .top = 0.0F,
                                     .right = MANO_THEME_STROKE,
                                     .bottom = 0.0F,
                                 });

        mano_surface_painter_label_centered(
            widget->painter, inner, label, label_size, MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(text, alpha));
    }

    mano_text_style_t arrow = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(
            mano_color_mix(mano_theme_disabled_text, mano_theme_secondary, on),
            alpha),
        MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    arrow.line_height = box.h;

    mano_surface_painter_draw_text(widget->painter,
                                   (mano_rect_t){
                                       .x = mano_rect_right(box) - ARROW_MARGIN,
                                       .y = box.y,
                                       .w = ARROW_WIDTH,
                                       .h = box.h,
                                   },
                                   DROPDOWN_ARROW, sizeof(DROPDOWN_ARROW) - 1,
                                   &arrow);

    return activated;
}

void mano_dropdown_widget_panel(mano_dropdown_widget_t *widget,
                                mano_widget_id_t id, mano_rect_t value_box,
                                const mano_dropdown_option_t *options,
                                size_t option_count, float reveal,
                                float opacity, bool has_current, size_t current,
                                bool appear) {
    if (options == NULL && option_count > 0) {
        return;
    }

    const dropdown_view view =
        measure_dropdown(widget, id, value_box, option_count,
                         (dropdown_fade){.reveal = reveal, .opacity = opacity});

    // The panel claims the wheel for its own box, so a list behind the pointer
    // scrolls nothing while the pointer sits in the open panel.
    mano_pointer_input_set_popup_wheel_area(mano_frame_pointer(widget->frame),
                                            view.panel);

    const mano_corners_t radius = mano_uniform_corners(MANO_THEME_PANEL_RADIUS);

    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    mano_draw_list_fill_rounded(
        draw, view.panel,
        mano_color_scaled_alpha(mano_theme_dialog, view.alpha), radius);

    mano_draw_list_stroke(
        draw, view.panel,
        mano_color_scaled_alpha(mano_theme_border, view.alpha), radius,
        MANO_THEME_STROKE);

    mano_draw_list_push_clip(draw, view.inner);

    const dropdown_row_context context = {
        .inner = view.inner,
        .rows = visible_row_range(option_count, view.offset, view.inner.h),
        .offset = view.offset,
        .row_width = view.row_width,
        .corner = MANO_THEME_PANEL_RADIUS - MANO_THEME_STROKE,
    };

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(widget->frame));

    const bool blocked =
        mano_focus_state_blocked(mano_frame_focus(widget->frame));

    for (size_t index = 0; index < option_count; ++index) {
        const dropdown_row_geometry geometry =
            dropdown_row_box(&context, index);

        const bool hot =
            geometry.painted && !blocked &&
            mano_rect_contains(geometry.visible_row, mouse.x, mouse.y);

        paint_dropdown_row(widget, (id * 31U) + (mano_widget_id_t)index + 1U,
                           &geometry, &options[index], view.alpha, hot,
                           has_current && index == current, appear);
    }

    // The panel is not a scroll area, so it pops the clip it pushed here and
    // paints its bar through the shared path, leaving scroll depth alone.
    mano_draw_list_pop_clip(draw);

    paint_dropdown_bar(widget, id, &view);
}

int mano_dropdown_widget_panel_pick(mano_dropdown_widget_t *widget,
                                    mano_widget_id_t id, mano_rect_t value_box,
                                    size_t option_count) {
    mano_focus_state_t *focus = mano_frame_focus(widget->frame);

    if (mano_focus_state_blocked(focus)) {
        return -1;
    }

    const mano_rect_t panel = mano_layout_engine_dropdown_panel_box(
        mano_frame_metrics_of_const(widget->frame), value_box, option_count,
        1.0F);

    // The panel claims the wheel here, in the screen pass, so a region drawn
    // after this pick yields in the same frame. A faded or modally covered
    // panel claims nothing.
    mano_pointer_input_t *pointer = mano_frame_pointer(widget->frame);

    if (mano_focus_state_interactive(focus)) {
        mano_pointer_input_set_popup_wheel_area(pointer, panel);
    }

    const mano_rect_t inner = mano_rect_inset(
        panel, (mano_edge_insets_t){.left = MANO_THEME_STROKE,
                                    .top = MANO_THEME_STROKE,
                                    .right = MANO_THEME_STROKE,
                                    .bottom = MANO_THEME_STROKE});

    const float content = (float)option_count * ITEM_HEIGHT;

    const float maximum = maximum_of(content - inner.h, 0.0F);

    const float scroll = clamp_between(
        mano_frame_state(widget->frame, id)->scroll_shown, 0.0F, maximum);

    const float row_width = mano_scroll_content_width(inner, content);

    const visible_rows rows = visible_row_range(option_count, scroll, inner.h);

    const mano_widget_id_t first_item = (id * 31U) + 1U;

    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);

    const mano_point_t mouse = mano_pointer_input_mouse(pointer);

    int picked = -1;

    for (size_t index = rows.begin; index < rows.end; ++index) {
        const mano_rect_t item = {
            .x = inner.x,
            .y = inner.y - scroll + ((float)index * ITEM_HEIGHT),
            .w = row_width,
            .h = ITEM_HEIGHT,
        };

        const mano_widget_id_t item_id = first_item + (mano_widget_id_t)index;

        // The row already stops short of the scrollbar gutter, so a press in
        // the bar's band is never taken as a pick of the option behind it.
        const bool hot = mano_rect_contains(inner, mouse.x, mouse.y) &&
                         mano_rect_contains(item, mouse.x, mouse.y);

        if (buttons.pressed && mano_focus_state_pressed_id(focus) == 0 && hot) {
            mano_focus_state_set_pressed_id(focus, item_id);
        }

        if (buttons.released && mano_focus_state_pressed_id(focus) == item_id) {
            mano_focus_state_set_pressed_id(focus, 0);

            if (hot) {
                picked = (int)index;
            }
        }
    }

    // A press on a row that scrolled out of view still has to let the release
    // go, or that hidden row would hold the pointer for the rest of the
    // session; its id names no visible row, so the loop above never saw it.
    const mano_widget_id_t pressed = mano_focus_state_pressed_id(focus);

    if (buttons.released && pressed >= first_item &&
        (size_t)(pressed - first_item) < option_count &&
        (size_t)(pressed - first_item) >= rows.end) {
        mano_focus_state_set_pressed_id(focus, 0);
    }

    return picked;
}

mano_rect_t mano_dropdown_widget_panel_box(const mano_dropdown_widget_t *widget,
                                           mano_rect_t value_box,
                                           size_t option_count, float reveal) {
    return mano_layout_engine_dropdown_panel_box(
        mano_frame_metrics_of_const(widget->frame), value_box, option_count,
        reveal);
}
