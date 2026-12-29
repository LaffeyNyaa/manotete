#include "manotete/game/ui/card_grid_drawer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/widget_base.h"

static const float slot_follow_speed = 18.0F;
static const float slot_snap_distance = 0.5F;
static const float hover_speed = 8.0F;

void mano_reorder_list_reset(mano_reorder_list_view_t *view) {
    if (view == NULL) {
        return;
    }

    free(view->slots);
    memset(view, 0, sizeof(*view));
}

bool mano_reorder_list_active(const mano_reorder_list_view_t *view) {
    return view != NULL && view->dragging;
}

size_t mano_reorder_list_dragged(const mano_reorder_list_view_t *view) {
    return view->dragged;
}

mano_rect_t mano_reorder_list_box(const mano_reorder_list_view_t *view,
                                  mano_rect_t size, mano_point_t at) {
    mano_rect_t box;
    box.x = at.x - view->press_x;
    box.y = at.y - view->press_y;
    box.w = size.w;
    box.h = size.h;
    return box;
}

size_t mano_reorder_list_slot(const mano_reorder_list_view_t *view,
                              size_t index) {
    if (!view->dragging || view->dragged == view->drop) {
        return index;
    }

    const size_t from = view->dragged;
    const size_t to = view->drop;

    if (index == from) {
        return to;
    }

    if (from < to) {
        return index > from && index <= to ? index - 1 : index;
    }

    return index >= to && index < from ? index + 1 : index;
}

void mano_reorder_list_begin(mano_reorder_list_view_t *view, size_t index,
                             mano_point_t at, mano_rect_t slot) {
    view->dragging = true;
    view->moved = false;
    view->dragged = index;
    view->drop = index;
    view->press_x = at.x - slot.x;
    view->press_y = at.y - slot.y;
    view->touch_drag = false;
    view->slot_count = 0;
}

void mano_reorder_list_begin_touch(mano_reorder_list_view_t *view, size_t index,
                                   mano_rect_t slot) {
    view->dragging = true;
    view->moved = false;
    view->dragged = index;
    view->drop = index;
    view->press_x = slot.w * 0.5F;
    view->press_y = slot.h * 0.5F;
    view->touch_drag = true;
    view->slot_count = 0;
}

void mano_reorder_list_hover(mano_reorder_list_view_t *view, size_t slot) {
    if (!view->dragging) {
        return;
    }

    view->moved = true;
    view->drop = slot;
}

void mano_reorder_list_animate(mano_reorder_list_view_t *view, float delta,
                               const mano_rect_t *cells, size_t count) {
    if (!view->dragging || count == 0 || cells == NULL) {
        view->slot_count = 0;
        return;
    }

    if (view->slot_count != count) {
        free(view->slots);
        view->slots = malloc(count * sizeof(*view->slots));
        view->slot_count = view->slots == NULL ? 0 : count;

        if (view->slots == NULL) {
            return;
        }

        memcpy(view->slots, cells, count * sizeof(*cells));
    }

    const float amount = 1.0F - expf(-slot_follow_speed * delta);

    for (size_t index = 0; index < count; ++index) {
        const mano_rect_t target = cells[mano_reorder_list_slot(view, index)];
        mano_rect_t *box = &view->slots[index];

        box->x += (target.x - box->x) * amount;
        box->y += (target.y - box->y) * amount;

        if (fabsf(target.x - box->x) < slot_snap_distance &&
            fabsf(target.y - box->y) < slot_snap_distance) {
            box->x = target.x;
            box->y = target.y;
        }
    }
}

bool mano_reorder_list_end(mano_reorder_list_view_t *view, size_t *clicked) {
    if (!view->dragging) {
        return false;
    }

    const bool pressed = !view->moved && !view->touch_drag;
    const size_t dragged = view->dragged;

    view->dragging = false;
    view->moved = false;
    view->touch_drag = false;
    view->drop = dragged;
    view->slot_count = 0;

    if (pressed && clicked != NULL) {
        *clicked = dragged;
    }

    return pressed;
}

mano_widget_id_t mano_card_grid_drawer_widget_key(const char *family,
                                                  size_t family_size,
                                                  size_t index,
                                                  mano_card_widget_t part) {
    return mano_widget_key_index(family, family_size,
                                 (index * (size_t)MANO_CARD_WIDGET_COUNT) +
                                     (size_t)part);
}

mano_rect_t
mano_card_grid_drawer_card_slot(mano_rect_t area, size_t index, size_t columns,
                                const mano_card_grid_style_t *style) {
    const size_t column = columns > 0 ? index % columns : 0;
    const size_t row = columns > 0 ? index / columns : index;
    mano_rect_t box;
    box.x = area.x + ((float)column * (style->width + style->gap));
    box.y = area.y + ((float)row * (style->height + style->gap));
    box.w = style->width;
    box.h = style->height;
    return box;
}

void mano_card_grid_drawer_draw_card_frame(mano_frame_t *frame,
                                           const mano_card_geometry_t *geometry,
                                           const mano_card_view_t *card,
                                           mano_widget_state_t *state,
                                           float opacity, bool plus) {
    mano_card_face_look_t look;
    look.tint = mano_theme_surface;
    look.has_border = false;
    look.border = mano_theme_border;
    look.image = card->image;
    look.image_aspect = card->image_aspect;
    look.fit = card->fit;
    look.image_dim = card->disabled ? 0.45F : 1.0F;
    look.opacity = opacity;

    mano_card_surface_draw_face(frame, geometry, &look);

    const float blend = mano_widget_approach_select(
        frame, state, card->selected, MANO_HOVER_SPEED);

    const mano_card_feedback_t feedback = {state->hover, state->press, blend,
                                           opacity};

    mano_card_surface_draw_feedback(frame, geometry, &feedback);

    const mano_color_t name_tint =
        mano_color_mix(card->name_tint, mano_theme_body_text_hover, blend);

    const mano_card_bar_look_t bar = {card->name,
                                      card->name_size,
                                      name_tint,
                                      MANO_CARD_BAR_HEIGHT,
                                      MANO_THEME_CARD_NAME_SIZE,
                                      false,
                                      false,
                                      opacity};

    mano_card_surface_draw_bar(frame, geometry, &bar);

    if (plus) {
        mano_card_surface_draw_plus_mark(frame, geometry, opacity);
    }
}

void mano_card_grid_drawer_sync_drag_slots(mano_frame_t *frame, size_t count,
                                           mano_reorder_list_view_t *reorder,
                                           mano_rect_t area,
                                           const mano_card_grid_style_t *style,
                                           size_t columns, bool dragging,
                                           bool has_dragged, size_t dragged) {
    mano_rect_t *cells = NULL;

    if (dragging && count > 0) {
        cells = malloc(count * sizeof(*cells));

        if (cells != NULL) {
            for (size_t slot = 0; slot < count; ++slot) {
                cells[slot] =
                    mano_card_grid_drawer_card_slot(area, slot, columns, style);
            }

            const mano_point_t mouse =
                mano_pointer_input_mouse(mano_frame_pointer(frame));

            for (size_t index = 0; index < count; ++index) {
                if (has_dragged && index == dragged) {
                    continue;
                }

                const size_t slot = mano_reorder_list_slot(reorder, index);

                if (mano_rect_contains(cells[slot], mouse.x, mouse.y)) {
                    mano_reorder_list_hover(reorder, slot);
                    break;
                }
            }
        }
    }

    if (reorder != NULL) {
        mano_reorder_list_animate(
            reorder, mano_frame_metrics_dt(mano_frame_metrics_of(frame)), cells,
            count);
    }

    free(cells);
}

void mano_card_grid_drawer_handle_delete_press(
    mano_frame_t *frame, mano_widget_id_t delete_id, bool over_delete,
    bool dragging, size_t index, mano_card_grid_result_t *result) {
    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);

    if (over_delete && buttons.pressed &&
        mano_focus_state_pressed_id(focus) == 0 && !dragging) {
        mano_focus_state_set_pressed_id(focus, delete_id);
    }

    if (buttons.released && mano_focus_state_pressed_id(focus) == delete_id) {
        mano_focus_state_set_pressed_id(focus, 0);

        if (over_delete) {
            result->has_deleted = true;
            result->deleted = index;
        }
    }
}

void mano_card_grid_drawer_draw_grid_card(
    mano_frame_t *frame, const char *family, size_t family_size, size_t index,
    const mano_card_view_t *card, mano_rect_t box,
    mano_reorder_list_view_t *reorder, bool dragging, bool *touch_started,
    mano_card_grid_result_t *result, float opacity) {
    const mano_card_geometry_t geometry =
        mano_card_geometry_for(box, MANO_THEME_CARD_RADIUS);

    const mano_widget_id_t body_id = mano_card_grid_drawer_widget_key(
        family, family_size, index, MANO_CARD_WIDGET_BODY);

    const mano_widget_id_t delete_id = mano_card_grid_drawer_widget_key(
        family, family_size, index, MANO_CARD_WIDGET_DELETE);

    mano_widget_state_t *body = mano_frame_state(frame, body_id);
    mano_widget_state_t *remove = mano_frame_state(frame, delete_id);

    const bool enabled = !card->disabled;
    // A card that is still fading in takes no input and shows no hover.
    const bool interactive = enabled && opacity >= 1.0F;
    const bool hot = interactive && mano_frame_hot(frame, box);

    const bool over_delete =
        card->deletable && interactive &&
        mano_frame_hot(frame, mano_card_cross_slot(geometry));

    mano_card_grid_drawer_handle_delete_press(frame, delete_id, over_delete,
                                              dragging, index, result);

    mano_frame_approach(
        frame, &body->hover,
        (mano_anim_glide_t){hot && !over_delete ? 1.0F : 0.0F, hover_speed});

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const mano_touch_gesture_t touch =
        mano_pointer_input_touch(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);

    const bool held =
        buttons.down && mano_focus_state_pressed_id(focus) == body_id;

    mano_frame_approach(
        frame, &body->press,
        (mano_anim_glide_t){held ? 1.0F : 0.0F, MANO_CARD_PRESS_SPEED});

    if (hot && !over_delete && buttons.pressed &&
        mano_focus_state_pressed_id(focus) == 0 && !dragging) {
        mano_focus_state_set_pressed_id(focus, body_id);

        if (reorder != NULL && !touch.finger_down) {
            mano_reorder_list_begin(
                reorder, index,
                mano_pointer_input_mouse(mano_frame_pointer(frame)), box);
        }
    }

    if (buttons.released && mano_focus_state_pressed_id(focus) == body_id) {
        mano_focus_state_set_pressed_id(focus, 0);

        if ((reorder == NULL || touch.finger_released) &&
            mano_frame_hot(frame, box)) {
            result->has_pressed = true;
            result->pressed = index;
        }
    }

    if (reorder != NULL && !dragging && !*touch_started && touch.long_pressed &&
        hot && !over_delete) {
        mano_reorder_list_begin_touch(reorder, index, box);
        *touch_started = true;
    }

    mano_card_grid_drawer_draw_card_frame(frame, &geometry, card, body, opacity,
                                          false);

    if (card->deletable && enabled) {
        mano_card_surface_draw_cross(frame, delete_id, remove, &geometry,
                                     interactive, opacity);
    }
}

void mano_card_grid_drawer_draw_plus_card(
    mano_frame_t *frame, const char *family, size_t family_size,
    mano_rect_t area, size_t count, size_t columns,
    const mano_card_grid_style_t *style, const char *plus_label,
    size_t plus_label_size, bool dragging, mano_card_grid_result_t *result,
    float opacity) {
    const mano_rect_t box =
        mano_card_grid_drawer_card_slot(area, count, columns, style);

    const mano_card_geometry_t geometry =
        mano_card_geometry_for(box, MANO_THEME_CARD_RADIUS);

    mano_card_view_t plus;
    memset(&plus, 0, sizeof(plus));
    plus.name = plus_label;
    plus.name_size = plus_label_size;
    plus.fit = MANO_CARD_FIT_FILL;
    plus.name_tint = mano_theme_body_text;

    const mano_widget_id_t id = mano_card_grid_drawer_widget_key(
        family, family_size, 0, MANO_CARD_WIDGET_PLUS);

    mano_widget_state_t *state = mano_frame_state(frame, id);
    const bool hot = opacity >= 1.0F && mano_frame_hot(frame, box);

    mano_frame_approach(frame, &state->hover,
                        (mano_anim_glide_t){hot ? 1.0F : 0.0F, hover_speed});

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);
    const bool held = buttons.down && mano_focus_state_pressed_id(focus) == id;

    mano_frame_approach(
        frame, &state->press,
        (mano_anim_glide_t){held ? 1.0F : 0.0F, MANO_CARD_PRESS_SPEED});

    if (hot && buttons.pressed && mano_focus_state_pressed_id(focus) == 0 &&
        !dragging) {
        mano_focus_state_set_pressed_id(focus, id);
    }

    if (buttons.released && mano_focus_state_pressed_id(focus) == id) {
        mano_focus_state_set_pressed_id(focus, 0);

        if (mano_frame_hot(frame, box)) {
            result->plus_pressed = true;
        }
    }

    mano_card_grid_drawer_draw_card_frame(frame, &geometry, &plus, state,
                                          opacity, true);
}

void mano_card_grid_drawer_draw_dragged_card(
    mano_frame_t *frame, const char *family, size_t family_size,
    const mano_card_view_t *card, size_t index,
    mano_reorder_list_view_t *reorder, const mano_card_grid_style_t *style,
    float opacity) {
    const mano_widget_id_t body_id = mano_card_grid_drawer_widget_key(
        family, family_size, index, MANO_CARD_WIDGET_BODY);

    mano_widget_state_t *state = mano_frame_state(frame, body_id);

    const mano_rect_t size = {0.0F, 0.0F, style->width, style->height};

    const mano_rect_t box = mano_reorder_list_box(
        reorder, size, mano_pointer_input_mouse(mano_frame_pointer(frame)));

    const mano_card_geometry_t geometry =
        mano_card_geometry_for(box, MANO_THEME_CARD_RADIUS);

    mano_card_grid_drawer_draw_card_frame(frame, &geometry, card, state,
                                          opacity, false);

    if (card->deletable && !card->disabled) {
        const mano_widget_id_t delete_id = mano_card_grid_drawer_widget_key(
            family, family_size, index, MANO_CARD_WIDGET_DELETE);

        mano_widget_state_t *remove = mano_frame_state(frame, delete_id);

        mano_card_surface_draw_cross(frame, delete_id, remove, &geometry, false,
                                     opacity);
    }
}

void mano_card_grid_drawer_apply_drop_result(mano_reorder_list_view_t *reorder,
                                             size_t card_count,
                                             mano_card_grid_result_t *result) {
    const size_t from = reorder->dragged;
    const size_t to = reorder->drop;
    const bool moved = reorder->moved;
    size_t clicked = 0;

    if (mano_reorder_list_end(reorder, &clicked)) {
        result->has_pressed = true;
        result->pressed = clicked;
    } else if (moved && from != to && from < card_count && to < card_count) {
        result->has_moved_from = true;
        result->moved_from = from;
        result->has_moved_to = true;
        result->moved_to = to;
    }
}

mano_card_grid_result_t
mano_cards_draw_grid(mano_frame_t *frame, const char *family,
                     size_t family_size, mano_rect_t area,
                     const mano_card_view_t *cards, size_t count,
                     const char *plus_label, size_t plus_label_size,
                     const mano_card_grid_style_t *style,
                     mano_reorder_list_view_t *reorder, float opacity) {
    mano_card_grid_result_t result;
    memset(&result, 0, sizeof(result));

    if (count == 0 && plus_label_size == 0) {
        return result;
    }

    const mano_card_grid_layout_t layout =
        mano_cards_measure_grid(area, count, plus_label_size != 0, style);

    const bool dragging = mano_reorder_list_active(reorder);
    const bool has_dragged = dragging;
    const size_t dragged = dragging ? mano_reorder_list_dragged(reorder) : 0;

    mano_card_grid_drawer_sync_drag_slots(frame, count, reorder, area, style,
                                          layout.columns, dragging, has_dragged,
                                          dragged);

    bool touch_started = false;

    for (size_t index = 0; index < count; ++index) {
        if (has_dragged && index == dragged) {
            continue;
        }

        const mano_rect_t box = dragging && reorder->slot_count == count
                                    ? reorder->slots[index]
                                    : mano_card_grid_drawer_card_slot(
                                          area, index, layout.columns, style);

        mano_card_grid_drawer_draw_grid_card(
            frame, family, family_size, index, &cards[index], box, reorder,
            dragging, &touch_started, &result, opacity);
    }

    if (plus_label_size != 0) {
        mano_card_grid_drawer_draw_plus_card(
            frame, family, family_size, area, count, layout.columns, style,
            plus_label, plus_label_size, dragging, &result, opacity);
    }

    if (has_dragged && dragged < count) {
        mano_card_grid_drawer_draw_dragged_card(frame, family, family_size,
                                                &cards[dragged], dragged,
                                                reorder, style, opacity);
    }

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const bool finger_released =
        mano_pointer_input_touch(mano_frame_pointer(frame)).finger_released;

    if (mano_reorder_list_active(reorder) &&
        (buttons.released || finger_released)) {
        mano_card_grid_drawer_apply_drop_result(reorder, count, &result);
    }

    return result;
}
