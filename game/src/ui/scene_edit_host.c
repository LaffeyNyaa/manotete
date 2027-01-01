#include "manotete/game/ui/scene_edit_host.h"

#include <stdlib.h>

#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/scene_edit.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/scene_edit_layout.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

void mano_scene_edit_host_draw(const mano_game_t *game) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    mano_map_t *map_data = mano_game_current_map(game);
    mano_scene_t *item = mano_game_current_scene(game);

    if (map_data == NULL || item == NULL) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            (mano_rect_t){.x = 0.0F,
                          .y = 0.0F,
                          .w = (float)mano_frame_metrics_dp_width(
                              mano_frame_metrics_of(frame)),
                          .h = (float)mano_frame_metrics_dp_height(
                              mano_frame_metrics_of(frame))},
            mano_theme_backdrop);

        mano_game_set_screen(game, MANO_SCREEN_MAP_EDIT);
        return;
    }

    if (mano_game_scene_view(game) == NULL) {
        mano_scene_state_t *view = calloc(1U, sizeof(*view));

        if (view == NULL) {
            return;
        }

        mano_scene_state_init(view);
        *mano_game_scene_view_slot(game) = view;
    }

    mano_scene_state_t *view = mano_game_scene_view(game);

    const mano_scene_edit_panel_boxes_t layout =
        mano_scene_edit_layout_measure_panel(frame);

    const mano_scene_edit_form_rows_t rows =
        mano_scene_edit_layout_measure_rows();

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        (mano_rect_t){.x = 0.0F,
                                      .y = 0.0F,
                                      .w = (float)mano_frame_metrics_dp_width(
                                          mano_frame_metrics_of(frame)),
                                      .h = (float)mano_frame_metrics_dp_height(
                                          mano_frame_metrics_of(frame))},
                        mano_theme_backdrop);

    bool blocking = false;
    mano_scene_edit_prepare(game, frame, view, editor, &blocking);

    mano_input_block_t *guard =
        blocking ? mano_input_block_create(frame) : NULL;

    mano_scene_edit_navigation(game, frame, view, editor, blocking);
    mano_screen_page_panel(frame, layout.panel);

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    mano_input_block_t *outside =
        !mano_rect_contains(layout.panel, mouse.x, mouse.y)
            ? mano_input_block_create(frame)
            : NULL;

    const float content_full = layout.content_w;

    const float initial_height =
        rows.adjacent_section +
        mano_scene_edit_adjacent_panel_height(frame, item, content_full) +
        (MANO_SCENE_EDIT_PANEL_PADDING * 2.0F);

    const float gutter = mano_scroll_gutter_for(layout.scroll, initial_height);
    const float content_w = content_full - gutter;

    const float content_height =
        rows.adjacent_section +
        mano_scene_edit_adjacent_panel_height(frame, item, content_w) +
        (MANO_SCENE_EDIT_PANEL_PADDING * 2.0F);

    if (view->adjacent.dragging && view->adjacent.touch_drag) {
        mano_pointer_input_clear_pan(mano_frame_pointer(frame));
    }

    const mano_widget_id_t scroll_id = mano_widget_key("scene-scroll", 12);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, layout.scroll, content_height);

    mano_panel_block_t *covered = mano_panel_block_create(frame);

    const mano_scene_field_geometry_t geometry = {
        .content_w = content_w,
        .origin = layout.content_top - offset,
    };

    mano_scene_edit_draw_fields(game, frame, view, map_data, item, &geometry,
                                covered);

    mano_panel_block_destroy(covered);

    const mano_scroll_view_t scroll_view = {.content_height = content_height,
                                            .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                layout.scroll, scroll_view, 1.0F);

    mano_input_block_destroy(outside);
    mano_input_block_destroy(guard);

    if (mano_fade_visible(&view->adjacent_modal)) {
        mano_scene_edit_draw_adjacent_modal(game, frame, view);
    }
}
