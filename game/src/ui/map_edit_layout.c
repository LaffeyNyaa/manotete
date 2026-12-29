#include "manotete/game/ui/map_edit_layout.h"

#include <math.h>

#include "manotete/engine/ui/widget_common.h"

mano_rect_t mano_map_floor_overlay_box(mano_rect_t canvas_inner) {
    const float available =
        fmaxf(canvas_inner.w - (MANO_MAP_FLOOR_LEFT + MANO_MAP_FLOOR_RIGHT_GAP),
              0.0F);

    return (mano_rect_t){
        .x = canvas_inner.x + MANO_MAP_FLOOR_LEFT,
        .y = canvas_inner.y + MANO_MAP_FLOOR_TOP,
        .w = fminf(MANO_MAP_FLOOR_WIDTH, available),
        .h = MANO_ROW_HEIGHT,
    };
}

mano_rect_t mano_map_coordinates_overlay_box(mano_rect_t canvas_inner) {
    const float width =
        fminf(MANO_MAP_COORDINATES_WIDTH,
              fmaxf(canvas_inner.w - MANO_MAP_COORDINATES_RIGHT, 0.0F));

    return (mano_rect_t){
        .x = mano_rect_right(canvas_inner) - MANO_MAP_COORDINATES_RIGHT - width,
        .y = canvas_inner.y + MANO_MAP_COORDINATES_TOP,
        .w = width,
        .h = MANO_MAP_COORDINATES_HEIGHT,
    };
}

mano_point_t mano_map_camera_project(const mano_canvas_camera_t *camera,
                                     float x, float y) {
    return (mano_point_t){
        .x = camera->origin.x + camera->pan_x + (x * camera->ratio),
        .y = camera->origin.y + camera->pan_y + (y * camera->ratio),
    };
}

mano_point_t mano_map_camera_unproject(const mano_canvas_camera_t *camera,
                                       mano_point_t point) {
    const float ratio = camera->ratio != 0.0F ? camera->ratio : 1.0F;

    return (mano_point_t){
        .x = (point.x - camera->origin.x - camera->pan_x) / ratio,
        .y = (point.y - camera->origin.y - camera->pan_y) / ratio,
    };
}
