#include "manotete/game/ui/map_edit_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_music_modal.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/thumbnail_reveal.h"

#define MAP_META_PADDING 16.0F
#define MAP_BODY_TOP_GAP 16.0F
#define MAP_META_SHARE 0.33F
#define MAP_CANVAS_GAP 12.0F
#define MAP_SPLIT_MIN_WIDTH 560.0F
#define MAP_META_VERTICAL_SHARE 0.46F

void mano_map_state_init(mano_map_state_t *view) {
    memset(view, 0, sizeof(*view));
    view->synced_map = SIZE_MAX;
    view->canvas_fade = (mano_fade_t){.speed = 3.0F};
    view->context_menu = (mano_fade_t){.speed = 8.0F};
    view->delete_modal = (mano_fade_t){.speed = 8.0F};
    view->music_modal = (mano_fade_t){.speed = 8.0F};
    view->package_message_modal = (mano_fade_t){.speed = 8.0F};
}

void mano_map_state_destroy(mano_map_state_t *view) {
    if (view == NULL) {
        return;
    }

    free(view->ghosts);
    free(view->places);
    free(view->cards);
    free(view->lines);
    free(view->name.data);
    free(view->background.data);
    free(view->background_sync);
    free(view->background_edit_text);
    free(view->floors);
    memset(view, 0, sizeof(*view));
}

mano_map_layout_t mano_map_edit_measure_layout(const mano_frame_t *frame) {
    const mano_rect_t area = mano_screen_page_body(frame, MAP_BODY_TOP_GAP);
    mano_map_layout_t layout = {0};

    if (area.w < MAP_SPLIT_MIN_WIDTH) {
        const float meta_height = area.h * MAP_META_VERTICAL_SHARE;

        layout.meta = (mano_rect_t){
            .x = area.x, .y = area.y, .w = area.w, .h = meta_height};

        layout.canvas =

            (mano_rect_t){.x = area.x,
                          .y = area.y + meta_height + MAP_CANVAS_GAP,
                          .w = area.w,
                          .h = area.h - meta_height - MAP_CANVAS_GAP};
    } else {
        const float meta_width = area.w * MAP_META_SHARE;

        layout.meta = (mano_rect_t){
            .x = area.x, .y = area.y, .w = meta_width, .h = area.h};

        layout.canvas = (mano_rect_t){.x = area.x + meta_width + MAP_CANVAS_GAP,
                                      .y = area.y,
                                      .w = area.w - meta_width - MAP_CANVAS_GAP,
                                      .h = area.h};
    }

    layout.meta_scroll =
        mano_rect_inset_uniform(layout.meta, MANO_THEME_STROKE);

    layout.meta_content =
        mano_rect_inset_uniform(layout.meta_scroll, MAP_META_PADDING);

    layout.canvas_inner =
        mano_rect_inset_uniform(layout.canvas, MANO_THEME_STROKE);

    layout.canvas_hot = (mano_rect_t){.x = layout.canvas_inner.x,
                                      .y = layout.canvas_inner.y,
                                      .w = layout.canvas.w,
                                      .h = layout.canvas.h};

    return layout;
}

bool mano_map_edit_advance_modals(const mano_game_t *game,
                                  const mano_frame_t *frame,
                                  const mano_map_state_t *view) {
    const bool delete_open = *mano_game_delete_confirm_open(game);

    const bool message_open =
        mano_package_flow_active_modal(mano_game_packages(game)) ==
        MANO_PACKAGE_MODAL_MESSAGE;

    mano_fade_sync(&view->context_menu,
                   mano_game_map_editor(game)->context_menu_open);

    mano_fade_sync(&view->delete_modal, delete_open);

    mano_fade_sync(&view->music_modal,
                   mano_game_map_editor(game)->music_modal_open);

    mano_fade_sync(&view->package_message_modal, message_open);
    mano_screen_advance_fade(frame, &view->context_menu);
    mano_screen_advance_fade(frame, &view->delete_modal);
    mano_screen_advance_fade(frame, &view->music_modal);
    mano_screen_advance_fade(frame, &view->package_message_modal);

    return delete_open || mano_fade_visible(&view->delete_modal) ||
           mano_game_map_editor(game)->music_modal_open ||
           mano_fade_visible(&view->music_modal) || message_open ||
           mano_fade_visible(&view->package_message_modal);
}

void mano_map_edit_handle_escape(const mano_game_t *game,
                                 const mano_frame_t *frame,
                                 mano_map_state_t *view,
                                 mano_map_editor_state_t *editor,
                                 bool blocking) {
    const mano_focus_state_t *focus = mano_frame_focus_const(frame);

    if (mano_focus_state_blocked(focus) || !mano_screen_consume_escape(frame) ||
        blocking || mano_game_import_job(game) != NULL ||
        mano_package_flow_busy(mano_game_packages(game))) {
        return;
    }

    if (*mano_game_delete_confirm_open(game)) {
        *mano_game_delete_confirm_open(game) = false;
    } else if (mano_package_flow_active_modal(mano_game_packages(game)) !=
               MANO_PACKAGE_MODAL_NONE) {
        mano_package_flow_set_active_modal(mano_game_packages(game),
                                           MANO_PACKAGE_MODAL_NONE);
    } else if (editor->music_modal_open ||
               mano_fade_visible(&view->music_modal)) {
        editor->music_modal_open = false;
        mano_map_music_stop_preview(game);
    } else if (editor->context_menu_open) {
        editor->context_menu_open = false;
    } else if (view->floor_open || view->spawn_open) {
        view->floor_open = false;
        view->spawn_open = false;
    } else if (mano_focus_state_focus_id(focus) != 0U) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
    } else {
        editor->panning = false;
        editor->context_menu_open = false;
        view->floor_open = false;
        view->spawn_open = false;
        mano_map_music_stop_preview(game);
        mano_game_set_screen(game, MANO_SCREEN_MAP_LIST);
    }
}

bool mano_map_edit_apply_canvas_input(const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      mano_map_state_t *view,
                                      const mano_map_layout_t *layout,
                                      const mano_canvas_camera_t *camera,
                                      bool has_hovered, size_t hovered) {
    (void)game;
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    const mano_pointer_input_t *pointer = mano_frame_pointer(frame);
    const mano_point_t mouse = mano_pointer_input_mouse(pointer);
    const mano_touch_gesture_t touch = mano_pointer_input_touch(pointer);
    const mano_wheel_state_t wheel = mano_pointer_input_wheel(pointer);
    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);
    const mano_focus_state_t *focus = mano_frame_focus_const(frame);

    const bool interactive =
        mano_focus_state_interactive(focus) && !mano_focus_state_blocked(focus);

    const bool area =
        interactive && mano_rect_contains(layout->canvas_hot, mouse.x, mouse.y);

    const bool pointing =
        area &&
        !mano_rect_contains(mano_map_floor_overlay_box(layout->canvas_inner),
                            mouse.x, mouse.y) &&
        !mano_rect_contains(
            mano_map_coordinates_overlay_box(layout->canvas_inner), mouse.x,
            mouse.y);

    (void)touch;
    (void)wheel;

    if (pointing && buttons.middle_pressed && !editor->context_menu_open) {
        editor->panning = true;
        editor->drag_mouse_x = mouse.x;
        editor->drag_mouse_y = mouse.y;
    }

    if (editor->panning) {
        if (buttons.middle_down) {
            editor->pan_x += mouse.x - editor->drag_mouse_x;
            editor->pan_y += mouse.y - editor->drag_mouse_y;
            editor->drag_mouse_x = mouse.x;
            editor->drag_mouse_y = mouse.y;
        } else {
            editor->panning = false;
        }
    }

    const float ratio = camera->ratio;

    if (pointing && buttons.right_pressed && !editor->context_menu_open) {
        editor->context_menu_x = mouse.x - layout->canvas_inner.x;
        editor->context_menu_y = mouse.y - layout->canvas_inner.y;
        editor->has_context_scene_index = false;
        editor->context_scene_index = -1;

        editor->context_world_x =
            (editor->context_menu_x - editor->pan_x) / ratio;

        editor->context_world_z =
            -(editor->context_menu_y - editor->pan_y - MANO_EDITOR_MAP_TOP) /
            ratio;

        editor->context_menu_open = true;
    }

    if (pointing && buttons.released &&
        mano_focus_state_pressed_id(focus) == 0U && has_hovered &&
        !editor->context_menu_open) {
        editor->scene_index = hovered;
        editor->panning = false;
        editor->context_menu_open = false;
        editor->adjacent_add_index = 0;
        editor->adjacent_add_open = false;
        editor->music_modal_open = false;
        editor->message[0] = '\0';
        view->floor_open = false;
        view->spawn_open = false;
        mano_map_music_stop_preview(game);
        mano_game_set_screen(game, MANO_SCREEN_SCENE_EDIT);
        return true;
    }

    return false;
}
