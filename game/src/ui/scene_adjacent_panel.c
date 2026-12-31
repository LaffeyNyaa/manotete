#include "manotete/game/ui/scene_adjacent_panel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_adjacency.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define ADJACENT_PADDING 12.0F
#define REMOVE_PADDING 16.0F
#define REMOVE_GAP 8.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static const char *adjacent_name(const mano_map_t *map_data, int target) {
    if (target < 0) {
        return "";
    }

    const mano_scene_t *scene =
        mano_map_scene_const_at(map_data, (size_t)target);

    return scene != NULL && scene->name != NULL ? scene->name : "";
}

static mano_rect_t *slot_boxes(size_t count, mano_rect_t area, float rows_top) {
    mano_rect_t *cells = calloc(count, sizeof(*cells));

    if (cells == NULL) {
        return NULL;
    }

    for (size_t slot = 0U; slot < count; ++slot) {
        cells[slot] = (mano_rect_t){
            .x = area.x,
            .y = rows_top + ((float)slot * (MANO_SCENE_ADJACENT_HEIGHT +
                                            MANO_SCENE_ADJACENT_GAP)),
            .w = area.w,
            .h = MANO_SCENE_ADJACENT_HEIGHT,
        };
    }

    return cells;
}

void mano_scene_adjacent_confirm_dialog(mano_game_t *game,
                                        mano_scene_state_t *view) {
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    mano_map_t *map_data = mano_game_current_map(game);
    const size_t choice = editor->adjacent_add_index;

    if (map_data != NULL && choice > 0U) {
        mano_scene_candidates_t candidates = {0};

        if (mano_scene_candidate_indices(map_data, editor->scene_index,
                                         &candidates) == MANO_OK &&
            choice <= candidates.count) {
            mano_map_scene_add_adjacent(map_data, editor->scene_index,
                                        candidates.items[choice - 1U]);

            (void)mano_store_map_save(mano_game_data(game), map_data);
        }

        mano_scene_candidates_destroy(&candidates);
    }

    editor->adjacent_add_open = false;
    editor->adjacent_add_index = 0;
    view->adjacent_dropdown.open = false;
    view->adjacent_dialog_open = false;
    memset(&view->adjacent, 0, sizeof(view->adjacent));
}

void mano_scene_adjacent_commit_changes(mano_game_t *game, mano_frame_t *frame,
                                        mano_scene_state_t *view,
                                        mano_map_t *map_data,
                                        const mano_scene_t *item,
                                        bool has_removed,
                                        size_t removed_index) {
    mano_map_editor_state_t *editor = mano_game_map_editor(game);

    if (has_removed && removed_index < mano_scene_adjacent_count(item)) {
        const int target = mano_scene_adjacent_at(item, removed_index);

        if (target >= 0) {
            mano_map_scene_remove_adjacent(map_data, editor->scene_index,
                                           (size_t)target);

            (void)mano_store_map_save(mano_game_data(game), map_data);
        }

        memset(&view->adjacent, 0, sizeof(view->adjacent));
        return;
    }

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const mano_touch_gesture_t touch =
        mano_pointer_input_touch(mano_frame_pointer(frame));

    const bool released = buttons.released || touch.finger_released;

    if (!mano_drag_list_active(&view->adjacent) || !released) {
        return;
    }

    const size_t from = mano_drag_list_dragged(&view->adjacent);
    const size_t to = view->adjacent.drop;
    const bool moved = view->adjacent.moved;
    size_t clicked = 0U;

    (void)mano_drag_list_end(&view->adjacent, &clicked);

    if (moved && from != to && from < mano_scene_adjacent_count(item) &&
        to < mano_scene_adjacent_count(item)) {
        mano_map_scene_move_adjacent(map_data, editor->scene_index, from, to);
        (void)mano_store_map_save(mano_game_data(game), map_data);
    }
}

void mano_scene_adjacent_draw_faces(mano_frame_t *frame, mano_rect_t name_box,
                                    const char *name, size_t name_size,
                                    mano_rect_t remove_box,
                                    const mano_scene_adjacent_face_t *face) {
    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    const mano_color_t name_face = mano_widget_with_state(
        mano_theme_control, mano_theme_control_hover, mano_theme_control_press,
        face->name_hover, face->name_press);

    const mano_color_t name_line = mano_widget_with_state(
        mano_theme_border, mano_theme_border_hover, mano_theme_border_press,
        face->name_hover, face->name_press);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, name_box, name_face, radius);
    mano_draw_list_stroke(draw, name_box, name_line, radius, MANO_THEME_STROKE);

    const mano_rect_t name_text = {
        .x = name_box.x + ADJACENT_PADDING + MANO_THEME_STROKE,
        .y = name_box.y,
        .w = name_box.w - (ADJACENT_PADDING * 2.0F),
        .h = name_box.h,
    };

    mano_form_elided_label(frame, name_text, name, name_size,
                           MANO_THEME_BODY_SIZE, mano_theme_body_text,
                           MANO_TEXT_ALIGN_LEFT);

    const mano_color_t remove_face = mano_widget_with_state(
        mano_theme_danger_press, mano_theme_danger, mano_theme_danger_deep,
        face->remove_hover, face->remove_press);

    const mano_color_t line_color = mano_widget_with_state(
        mano_theme_danger_deep, mano_theme_danger, mano_theme_danger_deep,
        face->remove_hover, face->remove_press);

    mano_draw_list_fill_rounded(draw, remove_box, remove_face, radius);

    mano_draw_list_stroke(draw, remove_box, line_color, radius,
                          MANO_THEME_STROKE);

    const char *label = TR("commonDelete");

    mano_screen_label(frame, remove_box, label, strlen(label), 18,
                      mano_theme_on_danger, MANO_TEXT_ALIGN_CENTER);
}

mano_scene_adjacent_row_result_t
mano_scene_adjacent_draw_row(mano_frame_t *frame, mano_rect_t row_box,
                             const char *name, size_t name_size, size_t index,
                             const mano_scene_adjacent_row_widths_t *widths) {
    const mano_rect_t name_box = {
        .x = row_box.x, .y = row_box.y, .w = widths->name, .h = row_box.h};

    const mano_rect_t remove_box = {.x = row_box.x + widths->name + REMOVE_GAP,
                                    .y = row_box.y,
                                    .w = widths->remove,
                                    .h = row_box.h};

    const mano_widget_id_t name_id =
        mano_widget_key_index("adjacent-name", 13, index);

    const mano_widget_id_t remove_id =
        mano_widget_key_index("adjacent-remove", 15, index);

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const bool row_hover = mano_frame_hot(frame, row_box);

    mano_scene_adjacent_row_result_t result = {0};

    result.pressed =
        buttons.pressed &&
        mano_focus_state_pressed_id(mano_frame_focus_const(frame)) == 0U &&
        row_hover &&
        !mano_rect_contains(
            remove_box, mano_pointer_input_mouse(mano_frame_pointer(frame)).x,
            mano_pointer_input_mouse(mano_frame_pointer(frame)).y);

    mano_widget_state_t *name_state = mano_frame_state(frame, name_id);
    (void)mano_widget_pressable(frame, name_id, name_box, name_state, true);

    mano_widget_state_t *remove_state = mano_frame_state(frame, remove_id);

    result.removed =
        mano_widget_pressable(frame, remove_id, remove_box, remove_state, true);

    mano_widget_state_t *row_state = mano_frame_state(
        frame, mano_widget_key_index("adjacent-row", 12, index));

    const mano_anim_glide_t goal = {.target = row_hover ? 1.0F : 0.0F,
                                    .speed = MANO_HOVER_SPEED};

    (void)mano_frame_approach(frame, &row_state->hover, goal);

    const mano_scene_adjacent_face_t face = {
        .name_hover = row_state->hover,
        .name_press = name_state->press,
        .remove_hover = remove_state->hover,
        .remove_press = remove_state->press,
    };

    mano_scene_adjacent_draw_faces(frame, name_box, name, name_size, remove_box,
                                   &face);

    return result;
}

float mano_scene_adjacent_empty_rows_height(mano_frame_t *frame, float width) {
    const char *hint = TR("sceneNoAdjacent");

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    return mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), hint,
        strlen(hint), &style, width);
}

void mano_scene_adjacent_hover_drag_slot(mano_scene_state_t *view,
                                         const mano_frame_t *frame,
                                         const mano_rect_t *cells,
                                         size_t cell_count) {
    const size_t dragged = mano_drag_list_dragged(&view->adjacent);

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer_const(frame));

    for (size_t index = 0U; index < cell_count; ++index) {
        if (index == dragged) {
            continue;
        }

        const size_t slot = mano_drag_list_slot(&view->adjacent, index);

        if (slot < cell_count &&
            mano_rect_contains(cells[slot], mouse.x, mouse.y)) {
            mano_drag_list_hover(&view->adjacent, slot);
            break;
        }
    }
}

mano_scene_adjacent_panel_layout_t
mano_scene_adjacent_measure_panel(mano_frame_t *frame, mano_rect_t area,
                                  float top) {
    const float add_top =
        top + MANO_FORM_SECTION_HEIGHT +
        fmaxf(MANO_SCENE_EDIT_SECTION_AFTER, MANO_SCENE_ADJACENT_GAP);

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    mano_text_engine_t *text =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const char *add_label = TR("commonAdd");
    const char *remove_label = TR("commonDelete");

    const float add_width =
        mano_text_engine_measure(text, add_label, strlen(add_label), &style) +
        ((REMOVE_PADDING + MANO_THEME_STROKE) * 2.0F);

    const float remove_width =
        mano_text_engine_measure(text, remove_label, strlen(remove_label),
                                 &style) +
        ((REMOVE_PADDING + MANO_THEME_STROKE) * 2.0F);

    return (mano_scene_adjacent_panel_layout_t){
        .add_top = add_top,
        .remove_width = remove_width,
        .name_width = area.w - remove_width - REMOVE_GAP,
        .rows_top =
            add_top + MANO_SCENE_ADJACENT_HEIGHT + MANO_SCENE_ADJACENT_GAP,
        .add_box = {.x = area.x,
                    .y = add_top,
                    .w = add_width,
                    .h = MANO_SCENE_ADJACENT_HEIGHT},
    };
}

void mano_scene_adjacent_draw_add_controls(
    mano_frame_t *frame, mano_map_editor_state_t *editor,
    mano_scene_state_t *view, const mano_map_t *map_data,
    const mano_scene_adjacent_panel_layout_t *layout) {
    const char *label = TR("commonAdd");

    const mano_button_style_t style = {
        .disabled = !mano_scene_has_candidates(map_data, editor->scene_index),
        .alpha = 1.0F,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("adjacent-add", 12),
            layout->add_box, label, strlen(label), &style)) {
        editor->adjacent_add_index = 0;
        editor->adjacent_add_open = true;
        view->adjacent_dropdown.open = false;
        view->adjacent_dialog_open = true;
    }
}

bool mano_scene_adjacent_draw_rows(
    mano_frame_t *frame, mano_scene_state_t *view, const mano_map_t *map_data,
    const mano_scene_t *item, mano_rect_t area,
    const mano_scene_adjacent_panel_layout_t *layout, size_t *removed_index) {
    const bool dragging = mano_drag_list_active(&view->adjacent);
    const size_t dragged = mano_drag_list_dragged(&view->adjacent);
    const size_t count = mano_scene_adjacent_count(item);

    const mano_touch_gesture_t touch =
        mano_pointer_input_touch(mano_frame_pointer(frame));

    const mano_scene_adjacent_row_widths_t widths = {
        .name = layout->name_width, .remove = layout->remove_width};

    mano_rect_t *cells =
        dragging ? slot_boxes(count, area, layout->rows_top) : NULL;

    if (cells != NULL) {
        mano_scene_adjacent_hover_drag_slot(view, frame, cells, count);

        mano_drag_list_animate(
            &view->adjacent,
            mano_frame_metrics_dt(mano_frame_metrics_of(frame)), cells, count);
    }

    for (size_t index = 0U; index < count; ++index) {
        if (dragging && index == dragged) {
            continue;
        }

        const mano_rect_t row_box =
            dragging && index < view->adjacent.slot_count
                ? view->adjacent.slots[index]
                : (mano_rect_t){
                      .x = area.x,
                      .y = layout->rows_top +
                           ((float)index * (MANO_SCENE_ADJACENT_HEIGHT +
                                            MANO_SCENE_ADJACENT_GAP)),
                      .w = area.w,
                      .h = MANO_SCENE_ADJACENT_HEIGHT};

        const int target = mano_scene_adjacent_at(item, index);
        const char *name = adjacent_name(map_data, target);

        const mano_scene_adjacent_row_result_t result =
            mano_scene_adjacent_draw_row(frame, row_box, name, strlen(name),
                                         index, &widths);

        const mano_rect_t name_box = {
            .x = row_box.x, .y = row_box.y, .w = widths.name, .h = row_box.h};

        if (touch.long_pressed && !mano_drag_list_active(&view->adjacent) &&
            mano_frame_hot(frame, name_box)) {
            mano_drag_list_begin_touch(&view->adjacent, index, row_box);
        } else if (result.pressed && !touch.finger_down) {
            mano_drag_list_begin(
                &view->adjacent, index,
                mano_pointer_input_mouse(mano_frame_pointer(frame)), row_box);
        }

        if (result.removed && !mano_drag_list_active(&view->adjacent)) {
            free(cells);
            *removed_index = index;
            return true;
        }
    }

    free(cells);
    return false;
}

void mano_scene_adjacent_draw_empty(mano_frame_t *frame, mano_rect_t area,
                                    float rows_top) {
    const char *hint = TR("sceneNoAdjacent");
    const float height = mano_scene_adjacent_empty_rows_height(frame, area.w);

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, height, MANO_FONT_FACE_BODY);

    mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)),
        mano_surface_painter_draw(mano_frame_surfaces(frame)), hint,
        strlen(hint),
        (mano_rect_t){.x = area.x, .y = rows_top, .w = area.w, .h = height},
        &style);
}

void mano_scene_adjacent_draw_held_row(
    mano_frame_t *frame, mano_scene_state_t *view, const mano_map_t *map_data,
    const mano_scene_t *item, mano_rect_t area,
    const mano_scene_adjacent_panel_layout_t *layout) {
    const size_t dragged = mano_drag_list_dragged(&view->adjacent);
    const int target = mano_scene_adjacent_at(item, dragged);

    if (target < 0) {
        return;
    }

    const mano_rect_t held_row = mano_drag_list_box(
        &view->adjacent,
        (mano_rect_t){.x = area.w, .y = MANO_SCENE_ADJACENT_HEIGHT},
        mano_pointer_input_mouse(mano_frame_pointer(frame)));

    const mano_rect_t name_box = {.x = held_row.x,
                                  .y = held_row.y,
                                  .w = layout->name_width,
                                  .h = held_row.h};

    const mano_rect_t remove_box = {.x = held_row.x + layout->name_width +
                                         REMOVE_GAP,
                                    .y = held_row.y,
                                    .w = layout->remove_width,
                                    .h = held_row.h};

    const char *name = adjacent_name(map_data, target);
    const mano_scene_adjacent_face_t face = {0};

    mano_scene_adjacent_draw_faces(frame, name_box, name, strlen(name),
                                   remove_box, &face);
}
