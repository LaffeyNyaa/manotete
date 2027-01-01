#include "manotete/game/ui/map_edit.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/store.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/map_edit_canvas.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_meta.h"
#include "manotete/game/ui/map_edit_overlays.h"
#include "manotete/game/ui/map_edit_page.h"
#include "manotete/game/ui/map_music_modal.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/thumbnail_reveal.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static bool scene_at(const mano_link_card_t *places, size_t count, float x,
                     float y, size_t *out_index) {
    for (size_t index = count; index > 0U; --index) {
        const size_t current = index - 1U;
        const mano_link_card_t *place = &places[current];

        if (place->visible && x >= place->x && x < place->x + place->width &&
            y >= place->y && y < place->y + place->height) {
            *out_index = current;
            return true;
        }
    }

    return false;
}

static void draw_header(mano_game_t *game, mano_frame_t *frame,
                        mano_map_editor_state_t *editor, mano_map_state_t *view,
                        const mano_map_t *map_data) {
    const char *title = TR("mapEdit");
    const char *export_label = TR("commonExport");

    if (mano_screen_page_header(frame, title, strlen(title), true, 1.0F)) {
        editor->music_modal_open = false;
        editor->context_menu_open = false;
        view->floor_open = false;
        view->spawn_open = false;
        mano_map_music_stop_preview(game);
        mano_game_set_screen(game, MANO_SCREEN_MAP_LIST);
    }

    if (mano_screen_draw_header_action(frame, mano_widget_key("map-export", 10),
                                       export_label, strlen(export_label))) {
        const char *extension = "manotetemap";

        const mano_text_result_t filename = mano_game_package_export_filename(
            map_data->name != NULL ? map_data->name : "",
            map_data->id != NULL ? map_data->id : "", extension);

        if (filename.status == MANO_OK && filename.text != NULL) {
            mano_game_start_import(game, MANO_DIALOG_KIND_MAP_EXPORT,
                                   filename.text, strlen(filename.text));

            free(filename.text);
        }
    }
}

void mano_map_edit_host_draw(const mano_game_t *game) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    mano_map_t *map_data = mano_game_current_map(game);

    if (map_data == NULL) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            (mano_rect_t){.x = 0.0F,
                          .y = 0.0F,
                          .w = (float)mano_frame_metrics_dp_width(
                              mano_frame_metrics_of(frame)),
                          .h = (float)mano_frame_metrics_dp_height(
                              mano_frame_metrics_of(frame))},
            mano_theme_backdrop);

        mano_game_set_screen(game, MANO_SCREEN_MAP_LIST);
        return;
    }

    if (mano_game_map_view(game) == NULL) {
        mano_map_state_t *view = calloc(1U, sizeof(*view));

        if (view == NULL) {
            return;
        }

        mano_map_state_init(view);
        *mano_game_map_view_slot(game) = view;
    }

    mano_map_state_t *view = mano_game_map_view(game);
    const mano_map_layout_t layout = mano_map_edit_measure_layout(frame);

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        (mano_rect_t){.x = 0.0F,
                                      .y = 0.0F,
                                      .w = (float)mano_frame_metrics_dp_width(
                                          mano_frame_metrics_of(frame)),
                                      .h = (float)mano_frame_metrics_dp_height(
                                          mano_frame_metrics_of(frame))},
                        mano_theme_backdrop);

    if (!view->canvas_ready) {
        view->canvas_ready = mano_screen_host_screen_assets_ready(
            mano_game_screens_ui(game), MANO_SCREEN_MAP_EDIT);
    }

    (void)mano_advance_thumbnail_reveal(frame, &view->canvas_fade,
                                        view->canvas_ready, false);

    if (view->synced_map != editor->map_index || !view->meta_ready) {
        mano_scroll_widget_reset(mano_frame_scrolling(frame),
                                 mano_widget_key("map-meta", 8));

        view->line_count = 0U;
        view->floor_open = false;
        view->spawn_open = false;

        if (editor->has_music_preview_index) {
            mano_map_music_stop_preview(game);
        }

        editor->music_modal_open = false;
    }

    mano_map_edit_sync_meta(game, view, editor, map_data);

    if (editor->has_floor_y && map_data->id != NULL) {
        (void)mano_map_floor_memory_set(&editor->floor_memory, map_data->id,
                                        editor->floor_y);
    }

    if (!editor->music_modal_open && editor->has_music_preview_index) {
        mano_map_music_stop_preview(game);
    }

    const bool blocking = mano_map_edit_advance_modals(game, frame, view);
    mano_map_edit_handle_escape(game, frame, view, editor, blocking);

    mano_input_block_t *guard =
        blocking ? mano_input_block_create(frame) : NULL;

    draw_header(game, frame, editor, view, map_data);

    mano_map_edit_draw_meta(game, frame, view, editor, &layout, map_data,
                            view->canvas_ready);

    mano_map_edit_canvas_sync_canvas(frame, view, editor, map_data);

    const float unit = MANO_EDITOR_MAP_SCALE * editor->zoom_shown;
    const float ratio = editor->zoom_shown / MANO_EDITOR_ZOOM_MAX;

    const mano_canvas_camera_t camera = {
        .origin = layout.canvas_inner,
        .pan_x = editor->pan_x,
        .pan_y = editor->pan_y,
        .ratio = ratio,
        .opacity = view->canvas_fade.current,
    };

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    const bool floor_box_hit = mano_rect_contains(
        mano_map_floor_overlay_box(layout.canvas_inner), mouse.x, mouse.y);

    const bool coordinates_hit = mano_rect_contains(
        mano_map_coordinates_overlay_box(layout.canvas_inner), mouse.x,
        mouse.y);

    const bool pointing =
        view->canvas_ready && !floor_box_hit && !coordinates_hit &&
        mano_rect_contains(layout.canvas_hot, mouse.x, mouse.y);

    size_t hovered = 0U;

    const bool has_hovered =
        pointing &&
        scene_at(view->places, view->place_count,
                 (mouse.x - layout.canvas_inner.x - editor->pan_x) / ratio,
                 (mouse.y - layout.canvas_inner.y - editor->pan_y -
                  MANO_EDITOR_MAP_TOP) /
                     ratio,
                 &hovered);

    const bool card_pressed =
        has_hovered &&
        mano_pointer_input_buttons(mano_frame_pointer(frame)).down &&
        mano_focus_state_pressed_id(mano_frame_focus_const(frame)) == 0U;

    (void)mano_map_edit_apply_canvas_input(game, frame, view, &layout, &camera,
                                           has_hovered, hovered);

    mano_map_edit_canvas_draw_body(game, frame, view, &layout, &camera,
                                   view->canvas_ready, has_hovered, hovered,
                                   card_pressed);

    mano_panel_block_t *covered = mano_panel_block_create(frame);

    if (covered != NULL && view->canvas_ready) {
        mano_panel_block_cover(covered, view->floor_open,
                               mano_map_floor_overlay_box(layout.canvas_inner),
                               view->floor_count);
    }

    mano_map_edit_draw_floor_dropdown(frame, editor, view, &layout,
                                      view->canvas_ready, view->floors,
                                      view->floor_count);

    mano_map_edit_draw_coordinates(frame, &layout, editor, unit,
                                   view->canvas_ready);

    mano_map_edit_draw_context_menu(game, frame, editor, view, map_data,
                                    &layout);

    mano_panel_block_destroy(covered);

    mano_input_block_destroy(guard);
    mano_map_edit_draw_modals(game, frame, view);
}
