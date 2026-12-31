#include "manotete/game/ui/card_grid_drawer.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/widget_base.h"

static const float slot_glide_seconds = 0.22F;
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

static mano_rect_t *slot_layer(mano_reorder_list_view_t *view, size_t layer) {
    return view->slots + (view->slot_count * layer);
}

static float *slot_clocks(mano_reorder_list_view_t *view) {
    return (float *)(view->slots + (view->slot_count * 3U));
}

void mano_reorder_list_animate(mano_reorder_list_view_t *view, float delta,
                               const mano_rect_t *cells, size_t count) {
    if (!view->dragging || count == 0 || cells == NULL) {
        view->slot_count = 0;
        return;
    }

    if (view->slot_count != count) {
        free(view->slots);
        // The glide layers share one allocation with `slots`: editor states
        // free the slots pointer directly, so a second allocation would leak
        // there.
        const size_t stride = (3U * sizeof(mano_rect_t)) + sizeof(float);
        view->slots = malloc(count * stride);
        view->slot_count = view->slots == NULL ? 0U : count;

        if (view->slots == NULL) {
            return;
        }

        memcpy(view->slots, cells, count * sizeof(*cells));
        memcpy(slot_layer(view, 1U), cells, count * sizeof(*cells));
        memcpy(slot_layer(view, 2U), cells, count * sizeof(*cells));
        memset(slot_clocks(view), 0, count * sizeof(float));
    }

    mano_rect_t *froms = slot_layer(view, 1U);
    mano_rect_t *goals = slot_layer(view, 2U);
    float *clocks = slot_clocks(view);

    for (size_t index = 0; index < count; ++index) {
        const mano_rect_t goal = cells[mano_reorder_list_slot(view, index)];
        mano_rect_t *box = &view->slots[index];

        if (goal.x != goals[index].x || goal.y != goals[index].y) {
            froms[index] = *box;
            goals[index] = goal;
            clocks[index] = 0.0F;
        }

        if (clocks[index] < slot_glide_seconds) {
            clocks[index] += delta;

            if (clocks[index] > slot_glide_seconds) {
                clocks[index] = slot_glide_seconds;
            }
        }

        *box = mano_cards_glide_box(froms[index], goals[index],
                                    clocks[index] / slot_glide_seconds);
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

static const float motion_glide_seconds = 0.24F;
static const float motion_appear_seconds = 0.22F;
static const float motion_appear_scale = 0.96F;

// The add card's identity in the motion list; a stored id never starts with a
// control byte, so it cannot collide with a real card.
static const char motion_plus_identity[] = "\x01plus";

static mano_widget_id_t motion_widget_key(const char *family,
                                          size_t family_size, char part,
                                          const char *key, size_t key_size) {
    char *suffix = malloc(key_size + 1U);

    if (suffix == NULL) {
        return 0U;
    }

    suffix[0] = part;

    if (key_size > 0U) {
        memcpy(suffix + 1U, key, key_size);
    }

    const mano_widget_suffix_t parts = {
        .prefix = family,
        .prefix_size = family_size,
        .suffix = suffix,
        .suffix_size = key_size + 1U,
    };

    const mano_widget_id_t id = mano_widget_key_suffix(parts);
    free(suffix);
    return id;
}

static void motion_discard(mano_card_motion_t *items, size_t count) {
    if (items == NULL) {
        return;
    }

    for (size_t index = 0; index < count; ++index) {
        free(items[index].key);
    }

    free(items);
}

static bool rect_matches(mano_rect_t left, mano_rect_t right) {
    return left.x == right.x && left.y == right.y && left.w == right.w &&
           left.h == right.h;
}

void mano_card_motion_list_reset(mano_card_motion_list_t *list) {
    if (list == NULL) {
        return;
    }

    motion_discard(list->items, list->count);
    list->items = NULL;
    list->count = 0U;
    list->fresh = true;
}

void mano_card_motion_list_sync(mano_card_motion_list_t *list,
                                const mano_card_view_t *cards, size_t count,
                                const char *plus_label, size_t plus_size,
                                const char *family, size_t family_size,
                                mano_rect_t area, size_t columns,
                                const mano_card_grid_style_t *style) {
    if (list == NULL) {
        return;
    }

    const bool has_plus = plus_label != NULL && plus_size > 0U;
    const size_t total = count + (has_plus ? 1U : 0U);
    mano_card_motion_t *previous = list->items;
    const size_t old_count = list->count;
    mano_card_motion_t *next = total > 0U ? calloc(total, sizeof(*next)) : NULL;

    if (total == 0U || next == NULL) {
        motion_discard(previous, old_count);
        list->items = NULL;
        list->count = 0U;
        list->fresh = false;
        return;
    }

    for (size_t index = 0; index < total; ++index) {
        const bool plus = index >= count;
        char buffer[32];
        size_t key_size = 0U;
        const char *key =
            plus ? motion_plus_identity
                 : mano_cards_identity(&cards[index], buffer, sizeof(buffer),
                                       index, &key_size);

        if (plus) {
            key_size = sizeof(motion_plus_identity) - 1U;
        }

        const mano_rect_t slot = mano_card_grid_drawer_card_slot(
            area, plus ? count : index, columns, style);

        mano_card_motion_t *item = &next[index];
        size_t match = SIZE_MAX;

        for (size_t old = 0; old < old_count; ++old) {
            if (mano_cards_key_equal(previous[old].key, previous[old].key_size,
                                     key, key_size)) {
                match = old;
                break;
            }
        }

        if (match != SIZE_MAX) {
            *item = previous[match];
            memset(&previous[match], 0, sizeof(previous[match]));

            if (!rect_matches(item->target, slot)) {
                item->from = item->box;
                item->target = slot;
                item->glide = 0.0F;
            }

            continue;
        }

        item->key = malloc(key_size + 1U);

        if (item->key == NULL) {
            motion_discard(next, index + 1U);
            motion_discard(previous, old_count);
            list->items = NULL;
            list->count = 0U;
            list->fresh = false;
            return;
        }

        if (key_size > 0U) {
            memcpy(item->key, key, key_size);
        }

        item->key[key_size] = '\0';
        item->key_size = key_size;

        if (plus) {
            item->body_id = mano_card_grid_drawer_widget_key(
                family, family_size, 0U, MANO_CARD_WIDGET_PLUS);
        } else {
            item->body_id =
                motion_widget_key(family, family_size, 'b', key, key_size);
            item->delete_id =
                motion_widget_key(family, family_size, 'd', key, key_size);
        }

        if (item->body_id == 0U) {
            item->body_id = mano_card_grid_drawer_widget_key(
                family, family_size, index, MANO_CARD_WIDGET_BODY);
        }

        if (item->delete_id == 0U) {
            item->delete_id = mano_card_grid_drawer_widget_key(
                family, family_size, index, MANO_CARD_WIDGET_DELETE);
        }

        item->box = slot;
        item->from = slot;
        item->target = slot;
        item->glide = motion_glide_seconds;
        item->appear = list->fresh ? motion_appear_seconds : 0.0F;
    }

    motion_discard(previous, old_count);
    list->items = next;
    list->count = total;
    list->fresh = false;
}

void mano_card_motion_list_advance(mano_card_motion_list_t *list, float delta) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_card_motion_t *item = &list->items[index];

        if (item->glide < motion_glide_seconds) {
            item->glide += delta;

            if (item->glide > motion_glide_seconds) {
                item->glide = motion_glide_seconds;
            }
        }

        item->box = mano_cards_glide_box(item->from, item->target,
                                         item->glide / motion_glide_seconds);

        if (item->appear < motion_appear_seconds) {
            item->appear += delta;

            if (item->appear > motion_appear_seconds) {
                item->appear = motion_appear_seconds;
            }
        }
    }
}

const mano_card_motion_t *
mano_card_motion_list_at(const mano_card_motion_list_t *list, size_t index) {
    if (list == NULL || index >= list->count) {
        return NULL;
    }

    return &list->items[index];
}

float mano_card_motion_alpha(const mano_card_motion_t *item) {
    return mano_cards_transition(item->appear, motion_appear_seconds);
}

bool mano_card_motion_settled(const mano_card_motion_t *item) {
    return item->glide >= motion_glide_seconds &&
           item->appear >= motion_appear_seconds;
}

float mano_card_motion_scale(const mano_card_motion_t *item) {
    return motion_appear_scale +
           ((1.0F - motion_appear_scale) * mano_card_motion_alpha(item));
}

static mano_card_face_look_t card_face_look(const mano_card_view_t *card,
                                            float opacity) {
    mano_card_face_look_t look;
    look.tint = mano_theme_surface;
    look.has_border = false;
    look.border = mano_theme_border;
    look.image = card->image;
    look.image_aspect = card->image_aspect;
    look.fit = card->fit;
    look.image_dim = card->disabled ? 0.45F : 1.0F;
    look.opacity = opacity;
    return look;
}

void mano_card_grid_drawer_draw_card_frame(mano_frame_t *frame,
                                           const mano_card_geometry_t *geometry,
                                           const mano_card_view_t *card,
                                           mano_widget_state_t *state,
                                           float opacity, bool plus) {
    const mano_card_face_look_t look = card_face_look(card, opacity);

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

void mano_card_grid_drawer_draw_ghost_card(mano_frame_t *frame,
                                           const mano_card_view_t *card,
                                           mano_rect_t box, float opacity) {
    const mano_card_geometry_t geometry =
        mano_card_geometry_for(box, MANO_THEME_CARD_RADIUS);
    const mano_card_face_look_t look = card_face_look(card, opacity);

    mano_card_surface_draw_face(frame, &geometry, &look);

    const mano_card_bar_look_t bar = {card->name,
                                      card->name_size,
                                      card->name_tint,
                                      MANO_CARD_BAR_HEIGHT,
                                      MANO_THEME_CARD_NAME_SIZE,
                                      false,
                                      false,
                                      opacity};

    mano_card_surface_draw_bar(frame, &geometry, &bar);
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

static void draw_grid_card_in(mano_frame_t *frame, const mano_card_view_t *card,
                              mano_rect_t box, mano_widget_id_t body_id,
                              mano_widget_id_t delete_id,
                              mano_reorder_list_view_t *reorder, bool dragging,
                              bool *touch_started, size_t index,
                              mano_card_grid_result_t *result, float opacity,
                              bool input_allowed) {
    const mano_card_geometry_t geometry =
        mano_card_geometry_for(box, MANO_THEME_CARD_RADIUS);

    mano_widget_state_t *body = mano_frame_state(frame, body_id);
    mano_widget_state_t *remove = mano_frame_state(frame, delete_id);

    const bool enabled = !card->disabled;
    // A card that is still fading in, moving or fading out takes no input and
    // shows no hover.
    const bool interactive = input_allowed && enabled && opacity >= 1.0F;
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

    const bool held = interactive && buttons.down &&
                      mano_focus_state_pressed_id(focus) == body_id;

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

        if (interactive && (reorder == NULL || touch.finger_released) &&
            mano_frame_hot(frame, box)) {
            result->has_pressed = true;
            result->pressed = index;
        }
    }

    if (reorder != NULL && touch_started != NULL && !dragging &&
        !*touch_started && touch.long_pressed && hot && !over_delete) {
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

void mano_card_grid_drawer_draw_grid_card(
    mano_frame_t *frame, const char *family, size_t family_size, size_t index,
    const mano_card_view_t *card, mano_rect_t box,
    mano_reorder_list_view_t *reorder, bool dragging, bool *touch_started,
    mano_card_grid_result_t *result, float opacity) {
    const mano_widget_id_t body_id = mano_card_grid_drawer_widget_key(
        family, family_size, index, MANO_CARD_WIDGET_BODY);

    const mano_widget_id_t delete_id = mano_card_grid_drawer_widget_key(
        family, family_size, index, MANO_CARD_WIDGET_DELETE);

    draw_grid_card_in(frame, card, box, body_id, delete_id, reorder, dragging,
                      touch_started, index, result, opacity, true);
}

void mano_card_grid_drawer_draw_keyed_card(
    mano_frame_t *frame, const mano_card_view_t *card, mano_rect_t box,
    mano_widget_id_t body_id, mano_widget_id_t delete_id, bool input_allowed,
    size_t index, mano_card_grid_result_t *result, float opacity) {
    draw_grid_card_in(frame, card, box, body_id, delete_id, NULL, false, NULL,
                      index, result, opacity, input_allowed);
}

void mano_card_grid_drawer_draw_plus_card_in(
    mano_frame_t *frame, const char *family, size_t family_size,
    mano_rect_t box, const char *plus_label, size_t plus_label_size,
    bool dragging, bool input_allowed, mano_card_grid_result_t *result,
    float opacity) {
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

    const bool interactive = input_allowed && opacity >= 1.0F;
    mano_widget_state_t *state = mano_frame_state(frame, id);
    const bool hot = interactive && mano_frame_hot(frame, box);

    mano_frame_approach(frame, &state->hover,
                        (mano_anim_glide_t){hot ? 1.0F : 0.0F, hover_speed});

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);
    const bool held =
        interactive && buttons.down && mano_focus_state_pressed_id(focus) == id;

    mano_frame_approach(
        frame, &state->press,
        (mano_anim_glide_t){held ? 1.0F : 0.0F, MANO_CARD_PRESS_SPEED});

    if (hot && buttons.pressed && mano_focus_state_pressed_id(focus) == 0 &&
        !dragging) {
        mano_focus_state_set_pressed_id(focus, id);
    }

    if (buttons.released && mano_focus_state_pressed_id(focus) == id) {
        mano_focus_state_set_pressed_id(focus, 0);

        if (interactive && mano_frame_hot(frame, box)) {
            result->plus_pressed = true;
        }
    }

    mano_card_grid_drawer_draw_card_frame(frame, &geometry, &plus, state,
                                          opacity, true);
}

void mano_card_grid_drawer_draw_plus_card(
    mano_frame_t *frame, const char *family, size_t family_size,
    mano_rect_t area, size_t count, size_t columns,
    const mano_card_grid_style_t *style, const char *plus_label,
    size_t plus_label_size, bool dragging, mano_card_grid_result_t *result,
    float opacity) {
    const mano_rect_t box =
        mano_card_grid_drawer_card_slot(area, count, columns, style);

    mano_card_grid_drawer_draw_plus_card_in(frame, family, family_size, box,
                                            plus_label, plus_label_size,
                                            dragging, true, result, opacity);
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
