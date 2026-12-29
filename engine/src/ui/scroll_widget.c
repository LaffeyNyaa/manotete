#include "manotete/engine/ui/scroll_widget.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_scroll_widget {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
};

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

static bool owns_scroll_input(mano_frame_t *frame, mano_rect_t area,
                              mano_scroll_scope_t scope) {
    mano_focus_state_t *focus = mano_frame_focus(frame);

    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const mano_point_t mouse = mano_pointer_input_mouse(pointer);

    if (scope == MANO_SCROLL_SCOPE_POPUP) {
        return mano_focus_state_interactive(focus) &&
               !mano_focus_state_blocked(focus) &&
               mano_rect_contains_point(area, mouse);
    }

    // A region yields the wheel and the pan to a popup panel or a focused
    // editor drawn over it, so the surface under the pointer never scrolls
    // twice.
    return mano_frame_hot(frame, area) &&
           !mano_rect_contains_point(
               mano_pointer_input_popup_wheel_area(pointer), mouse) &&
           !mano_rect_contains_point(
               mano_pointer_input_text_scroll_area(pointer), mouse);
}

static void scrollbar_press(mano_frame_t *frame, mano_widget_id_t id,
                            mano_widget_state_t *state,
                            mano_scroll_metrics_t metrics, mano_rect_t hit,
                            bool *follow_pointer) {
    mano_focus_state_t *focus = mano_frame_focus(frame);

    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);

    const mano_point_t mouse = mano_pointer_input_mouse(pointer);

    if (!mano_focus_state_interactive(focus) ||
        mano_focus_state_blocked(focus) || !buttons.pressed ||
        mano_focus_state_pressed_id(focus) != 0 ||
        !mano_rect_contains_point(hit, mouse)) {
        return;
    }

    const float bar_top =
        mano_scroll_metrics_bar_y(metrics, state->scroll_shown);

    // A press on the thumb holds it exactly where it was caught, so a long
    // thumb never jumps when grabbed near an end; a press beside it pages
    // instead.
    const bool on_thumb =
        mouse.y >= bar_top && mouse.y < bar_top + metrics.bar_height;

    mano_focus_state_set_pressed_id(focus, id);

    if (on_thumb) {
        state->dragging = true;
        state->scroll_grab = mouse.y - bar_top;
        *follow_pointer = true;

        return;
    }

    const bool above = mouse.y < bar_top;

    state->scroll += above ? -metrics.view.h : metrics.view.h;
}

static bool scroll_by_input(mano_frame_t *frame, mano_widget_id_t id,
                            mano_widget_state_t *state, bool owns_input,
                            mano_scroll_scope_t scope, bool finger_taken) {
    bool follow_pointer = false;

    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const mano_wheel_state_t wheel = mano_pointer_input_wheel(pointer);

    const mano_touch_gesture_t touch = mano_pointer_input_touch(pointer);

    // A wheel step is not a pointer the surface has to chase, so it leaves the
    // follow flag alone and only the pan takes it.
    if (owns_input && wheel.step != 0.0F && !wheel.used) {
        state->scroll -= wheel.step * MANO_WHEEL_STEP;
        mano_pointer_input_set_wheel_used(pointer, true);
    }

    if (owns_input && touch.panning && !state->dragging && !finger_taken) {
        state->scroll -= touch.pan_delta.y;

        follow_pointer = true;

        // A region that actually moved under the pan claims the finger, so a
        // control that did not grab it never scrolls the page either.
        if (scope == MANO_SCROLL_SCOPE_REGION) {
            mano_focus_state_set_touch_capture(mano_frame_focus(frame), id);
        }
    }

    return follow_pointer;
}

static bool scroll_by_bar(mano_frame_t *frame, mano_widget_id_t id,
                          mano_widget_state_t *state,
                          mano_scroll_metrics_t metrics, bool follow_pointer) {
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const mano_rect_t hit = mano_scrollbar_hit_rect(
        metrics, mano_pointer_input_touch(pointer).finger_down);

    scrollbar_press(frame, id, state, metrics, hit, &follow_pointer);

    if (state->dragging) {
        mano_focus_state_set_touch_capture(mano_frame_focus(frame), id);
    }

    if (state->dragging && metrics.range > 0.0F) {
        state->scroll = mano_scroll_metrics_drag_target(
            metrics, mano_pointer_input_mouse(pointer).y - state->scroll_grab);

        return true;
    }

    return follow_pointer;
}

static float settle_scroll(mano_frame_t *frame, mano_widget_state_t *state,
                           float maximum, bool follow_pointer) {
    state->scroll = clamp_between(state->scroll, 0.0F, maximum);
    state->scroll_shown = clamp_between(state->scroll_shown, 0.0F, maximum);

    if (follow_pointer ||
        fabsf(state->scroll_shown - state->scroll) < MANO_SCROLL_SNAP) {
        state->scroll_shown = state->scroll;
        return state->scroll_shown;
    }

    state->scroll_shown = mano_anim_ease(
        state->scroll_shown,
        (mano_anim_ease_motion_t){
            .target = state->scroll,
            .delta_time = mano_frame_metrics_dt(mano_frame_metrics_of(frame)),
            .rate = MANO_SCROLL_RATE,
        });

    return state->scroll_shown;
}

static void flatten_scroll(mano_frame_t *frame, mano_widget_state_t *state,
                           mano_rect_t area, mano_scroll_scope_t scope) {
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const mano_wheel_state_t wheel = mano_pointer_input_wheel(pointer);

    mano_focus_state_t *focus = mano_frame_focus(frame);

    // A popup panel still swallows the wheel over its box even when every
    // option fits, so the list behind it stays put while the panel is open.
    if (scope == MANO_SCROLL_SCOPE_POPUP &&
        mano_focus_state_interactive(focus) &&
        !mano_focus_state_blocked(focus) &&
        mano_rect_contains_point(area, mano_pointer_input_mouse(pointer)) &&
        wheel.step != 0.0F) {
        mano_pointer_input_set_wheel_used(pointer, true);
    }

    state->scroll = 0.0F;
    state->scroll_shown = 0.0F;
}

mano_scroll_widget_t *
mano_scroll_widget_create(mano_frame_t *frame,
                          mano_surface_painter_t *painter) {
    if (frame == NULL || painter == NULL) {
        return NULL;
    }

    mano_scroll_widget_t *widget = malloc(sizeof(*widget));

    if (widget == NULL) {
        return NULL;
    }

    widget->frame = frame;
    widget->painter = painter;

    return widget;
}

void mano_scroll_widget_destroy(mano_scroll_widget_t *widget) { free(widget); }

float mano_scroll_widget_area(mano_scroll_widget_t *widget, mano_widget_id_t id,
                              mano_rect_t box, float content_height) {
    const mano_scroll_metrics_t metrics =
        mano_scroll_metrics_for(box, content_height);

    const float offset = mano_scroll_widget_update_scroll(
        widget, id, box, metrics, MANO_SCROLL_SCOPE_REGION);

    mano_layout_engine_begin_scroll(mano_frame_layout(widget->frame),
                                    mano_surface_painter_draw(widget->painter),
                                    box);

    return offset;
}

void mano_scroll_widget_area_end(mano_scroll_widget_t *widget,
                                 mano_widget_id_t id, mano_rect_t box,
                                 mano_scroll_view_t view, float opacity) {
    // `begin_scroll` and `end_scroll` must stay in one scope with no early
    // return between them.
    mano_layout_engine_end_scroll(mano_frame_layout(widget->frame),
                                  mano_surface_painter_draw(widget->painter));

    const float alpha = clamp_unit(opacity);

    const mano_scroll_metrics_t metrics =
        mano_scroll_metrics_for(box, view.content_height);

    if (metrics.maximum <= 0.0F) {
        return;
    }

    mano_scroll_widget_draw_scrollbar(
        widget, mano_frame_state(widget->frame, id), metrics,
        (mano_scrollbar_view_t){
            .offset = view.offset,
            .alpha = alpha,
        },
        true);
}

void mano_scroll_widget_reset(mano_scroll_widget_t *widget,
                              mano_widget_id_t id) {
    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    state->scroll = 0.0F;
    state->scroll_shown = 0.0F;

    // A window can close the instant its scrollbar thumb is grabbed: dropping
    // the drag and its grip here stops a stale thumb from following a pointer
    // that no longer scrolls anything once the region is gone.
    state->dragging = false;
    state->scroll_grab = 0.0F;
}

void mano_scroll_widget_text_reset(mano_scroll_widget_t *widget,
                                   mano_widget_id_t id) {
    // The single-line field and the multi-line area share these widget state
    // fields, so one reset serves both: the scroll reset clears the offset
    // along with any drag left hanging, and folding the caret back also
    // collapses the selection.
    mano_scroll_widget_reset(widget, id);

    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    state->caret = 0;
    state->anchor = 0;
}

void mano_scroll_widget_reveal(mano_scroll_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t view,
                               float content_height, mano_rect_t item) {
    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    const float maximum = maximum_of(content_height - view.h, 0.0F);

    if (maximum <= 0.0F) {
        state->scroll = 0.0F;
        state->scroll_shown = 0.0F;
        return;
    }

    // `item` is handed in already drawn at this region's current offset, so it
    // is short of the top when its top sits above the view and short of the
    // bottom when its bottom runs past it. Each case moves by exactly the
    // overlap; nothing eases, so the reveal lands in one frame.
    float offset = clamp_between(state->scroll_shown, 0.0F, maximum);

    if (item.y < view.y) {
        offset -= view.y - item.y;
    } else if (mano_rect_bottom(item) > mano_rect_bottom(view)) {
        offset += mano_rect_bottom(item) - mano_rect_bottom(view);
    }

    offset = clamp_between(offset, 0.0F, maximum);

    state->scroll = offset;
    state->scroll_shown = offset;
}

float mano_scroll_widget_update_scroll(mano_scroll_widget_t *widget,
                                       mano_widget_id_t id, mano_rect_t area,
                                       mano_scroll_metrics_t metrics,
                                       mano_scroll_scope_t scope) {
    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    const float maximum = metrics.maximum;

    if (maximum <= 0.0F) {
        flatten_scroll(widget->frame, state, area, scope);
        return 0.0F;
    }

    const bool owns_input = owns_scroll_input(widget->frame, area, scope);

    if (state->dragging && !mano_widget_pointer_held(widget->frame)) {
        state->dragging = false;
    }

    const bool moved =
        scroll_by_input(widget->frame, id, state, owns_input, scope,
                        mano_widget_finger_taken(widget->frame, id));

    const bool follow_pointer =
        scroll_by_bar(widget->frame, id, state, metrics, moved);

    return settle_scroll(widget->frame, state, maximum, follow_pointer);
}

void mano_scroll_widget_draw_scrollbar(mano_scroll_widget_t *widget,
                                       mano_widget_state_t *state,
                                       mano_scroll_metrics_t metrics,
                                       mano_scrollbar_view_t view,
                                       bool enabled) {
    const bool hot = mano_frame_scrollbar_hot(widget->frame, metrics, enabled);

    mano_frame_approach(widget->frame, &state->bar_hover,
                        (mano_anim_glide_t){
                            .target = hot ? 1.0F : 0.0F,
                            .speed = MANO_HOVER_SPEED,
                        });

    const bool dragging = enabled && state->dragging;

    mano_frame_approach(widget->frame, &state->bar_drag,
                        (mano_anim_glide_t){
                            .target = dragging ? 1.0F : 0.0F,
                            .speed = MANO_PRESS_SPEED,
                        });

    mano_surface_painter_draw_scrollbar(widget->painter, state, metrics, view,
                                        hot, dragging);
}
