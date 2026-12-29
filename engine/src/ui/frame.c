#include "manotete/engine/ui/frame.h"

#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/tab_strip_widget.h"
#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/widget_registry.h"

struct mano_frame {
    mano_render_targets_t targets;
    mano_frame_metrics_t *metrics;
    mano_pointer_input_t *pointer;
    mano_keyboard_input_t *keys;
    mano_focus_state_t *focus;
    mano_widget_registry_t *registry;
    mano_deferred_layers_t *deferred;
    mano_layout_engine_t *layout;

    mano_surface_painter_t *surfaces;
    mano_button_widget_t *buttons;
    mano_text_field_widget_t *text_fields;
    mano_text_area_widget_t *text_areas;
    mano_scroll_widget_t *scrolling;
    mano_dropdown_widget_t *dropdowns;
    mano_tab_strip_widget_t *tab_strips;
};

static void release_parts(mano_frame_t *frame) {
    mano_tab_strip_widget_destroy(frame->tab_strips);
    mano_dropdown_widget_destroy(frame->dropdowns);
    mano_scroll_widget_destroy(frame->scrolling);
    mano_text_area_widget_destroy(frame->text_areas);
    mano_text_field_widget_destroy(frame->text_fields);
    mano_button_widget_destroy(frame->buttons);
    mano_surface_painter_destroy(frame->surfaces);

    frame->tab_strips = NULL;
    frame->dropdowns = NULL;
    frame->scrolling = NULL;
    frame->text_areas = NULL;
    frame->text_fields = NULL;
    frame->buttons = NULL;
    frame->surfaces = NULL;
}

mano_frame_t *mano_frame_create(void) {
    mano_frame_t *frame = calloc(1U, sizeof(mano_frame_t));

    if (frame == NULL) {
        return NULL;
    }

    frame->metrics = mano_frame_metrics_create();
    frame->pointer = mano_pointer_input_create();
    frame->keys = mano_keyboard_input_create();
    frame->focus = mano_focus_state_create();
    frame->registry = mano_widget_registry_create();
    frame->deferred = mano_deferred_layers_create();
    frame->layout = mano_layout_engine_create();

    if (frame->metrics == NULL || frame->pointer == NULL ||
        frame->keys == NULL || frame->focus == NULL ||
        frame->registry == NULL || frame->deferred == NULL ||
        frame->layout == NULL) {
        mano_frame_destroy(frame);
        return NULL;
    }

    return frame;
}

void mano_frame_destroy(mano_frame_t *frame) {
    if (frame == NULL) {
        return;
    }

    release_parts(frame);
    mano_layout_engine_destroy(frame->layout);
    mano_deferred_layers_destroy(frame->deferred);
    mano_widget_registry_destroy(frame->registry);
    mano_focus_state_destroy(frame->focus);
    mano_keyboard_input_destroy(frame->keys);
    mano_pointer_input_destroy(frame->pointer);
    mano_frame_metrics_destroy(frame->metrics);
    free(frame);
}

void mano_frame_attach(mano_frame_t *frame, mano_render_targets_t targets) {
    release_parts(frame);
    frame->targets = targets;

    frame->surfaces =
        mano_surface_painter_create(targets.draw, targets.text, frame->metrics);

    if (frame->surfaces != NULL) {
        frame->buttons = mano_button_widget_create(frame, frame->surfaces);

        frame->text_fields =
            mano_text_field_widget_create(frame, frame->surfaces);

        frame->text_areas =
            mano_text_area_widget_create(frame, frame->surfaces);

        frame->scrolling = mano_scroll_widget_create(frame, frame->surfaces);
        frame->dropdowns = mano_dropdown_widget_create(frame, frame->surfaces);

        frame->tab_strips =
            mano_tab_strip_widget_create(frame, frame->surfaces);
    }
}

void mano_frame_start(mano_frame_t *frame, mano_frame_begin_t input) {
    mano_frame_metrics_reset(frame->metrics, input.metrics);
    mano_pointer_input_set(frame->pointer, input.pointer);
    mano_focus_state_set(frame->focus, input.focus);
    mano_focus_state_set_touch_capture(frame->focus, input.touch_capture);
    mano_focus_state_set_focus_clicked(frame->focus, false);
    mano_focus_state_clear_text_focus(frame->focus);
    mano_deferred_layers_clear_popups(frame->deferred);
    mano_layout_engine_reset_depth(frame->layout);
}

bool mano_frame_hot(const mano_frame_t *frame, mano_rect_t area) {
    if (!mano_focus_state_interactive(frame->focus) ||
        mano_focus_state_blocked(frame->focus) || mano_rect_empty(area)) {
        return false;
    }

    const mano_point_t mouse = mano_pointer_input_mouse(frame->pointer);

    if (!mano_rect_contains_point(area, mouse)) {
        return false;
    }

    return frame->targets.draw == NULL ||
           mano_rect_contains_point(mano_draw_list_clip(frame->targets.draw),
                                    mouse);
}

bool mano_frame_approach(mano_frame_t *frame, float *value,
                         mano_anim_glide_t goal) {
    if (*value == goal.target) {
        return false;
    }

    const float step = mano_frame_metrics_dt(frame->metrics) * goal.speed;

    if (*value < goal.target) {
        const float next = *value + step;
        *value = next < goal.target ? next : goal.target;
    } else {
        const float next = *value - step;
        *value = next > goal.target ? next : goal.target;
    }

    return true;
}

bool mano_frame_consume_key(mano_frame_t *frame, uint32_t keycode) {
    return mano_keyboard_input_consume_key(frame->keys, keycode);
}

bool mano_frame_scrollbar_hot(const mano_frame_t *frame,
                              mano_scroll_metrics_t metrics, bool enabled) {
    if (!mano_focus_state_interactive(frame->focus) ||
        mano_focus_state_blocked(frame->focus) || !enabled) {
        return false;
    }

    const mano_touch_gesture_t touch = mano_pointer_input_touch(frame->pointer);

    const mano_point_t mouse = mano_pointer_input_mouse(frame->pointer);

    return mano_rect_contains_point(
        mano_scrollbar_hit_rect(metrics, touch.finger_down), mouse);
}

mano_widget_state_t *mano_frame_state(mano_frame_t *frame,
                                      mano_widget_id_t id) {
    return mano_widget_registry_state(frame->registry, id);
}

void mano_frame_clear_widgets(mano_frame_t *frame) {
    mano_widget_registry_clear(frame->registry);
    mano_focus_state_set_pressed_id(frame->focus, 0U);
    mano_focus_state_set_focus_id(frame->focus, 0U);
    mano_focus_state_set_touch_capture(frame->focus, 0U);
    mano_deferred_layers_clear_popups(frame->deferred);
    mano_layout_engine_reset_depth(frame->layout);

    // A screen switch drops the regions an old screen claimed too, or the new
    // screen's first frame would leave its wheel held by a dropdown or editor
    // that is already gone.
    mano_pointer_input_clear_areas(frame->pointer);
}

mano_surface_painter_t *mano_frame_surfaces(mano_frame_t *frame) {
    return frame->surfaces;
}

mano_button_widget_t *mano_frame_buttons(mano_frame_t *frame) {
    return frame->buttons;
}

mano_text_field_widget_t *mano_frame_text_fields(mano_frame_t *frame) {
    return frame->text_fields;
}

mano_text_area_widget_t *mano_frame_text_areas(mano_frame_t *frame) {
    return frame->text_areas;
}

mano_scroll_widget_t *mano_frame_scrolling(mano_frame_t *frame) {
    return frame->scrolling;
}

mano_dropdown_widget_t *mano_frame_dropdowns(mano_frame_t *frame) {
    return frame->dropdowns;
}

mano_tab_strip_widget_t *mano_frame_tab_strips(mano_frame_t *frame) {
    return frame->tab_strips;
}

mano_layout_engine_t *mano_frame_layout(mano_frame_t *frame) {
    return frame->layout;
}

mano_frame_metrics_t *mano_frame_metrics_of(mano_frame_t *frame) {
    return frame->metrics;
}

mano_pointer_input_t *mano_frame_pointer(mano_frame_t *frame) {
    return frame->pointer;
}

mano_keyboard_input_t *mano_frame_keys(mano_frame_t *frame) {
    return frame->keys;
}

mano_focus_state_t *mano_frame_focus(mano_frame_t *frame) {
    return frame->focus;
}

mano_widget_registry_t *mano_frame_registry(mano_frame_t *frame) {
    return frame->registry;
}

mano_deferred_layers_t *mano_frame_deferred(mano_frame_t *frame) {
    return frame->deferred;
}

const mano_surface_painter_t *
mano_frame_surfaces_const(const mano_frame_t *frame) {
    return frame->surfaces;
}

const mano_frame_metrics_t *
mano_frame_metrics_of_const(const mano_frame_t *frame) {
    return frame->metrics;
}

const mano_pointer_input_t *
mano_frame_pointer_const(const mano_frame_t *frame) {
    return frame->pointer;
}

const mano_keyboard_input_t *mano_frame_keys_const(const mano_frame_t *frame) {
    return frame->keys;
}

const mano_focus_state_t *mano_frame_focus_const(const mano_frame_t *frame) {
    return frame->focus;
}
