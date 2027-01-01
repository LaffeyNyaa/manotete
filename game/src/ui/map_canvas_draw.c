#include "manotete/game/ui/map_canvas_draw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

#define CANVAS_PI 3.14159265358979323846F
#define CARD_CHIP_RADIUS 5.0F

static uint64_t hash_text(uint64_t hash, const char *text) {
    for (const char *cursor = text != NULL ? text : ""; *cursor != '\0';
         ++cursor) {
        hash = (hash ^ (uint64_t)(unsigned char)*cursor) * 16777619U;
    }

    return hash;
}

static uint64_t hash_u32(uint64_t hash, uint32_t value) {
    for (size_t index = 0U; index < sizeof(value); ++index) {
        hash = (hash ^ (uint64_t)((value >> (index * 8U)) & 0xFFU)) * 16777619U;
    }

    return hash;
}

uint64_t mano_map_canvas_meta_source_hash(const mano_game_t *game,
                                          const mano_map_t *map_data) {
    uint64_t hash = 2166136261U;
    hash = hash_text(hash, map_data->name);
    hash = hash_text(hash, map_data->thumbnail);

    const mano_texture_id_t texture =
        map_data->thumbnail != NULL
            ? mano_game_resolve_texture(game, map_data->thumbnail)
            : MANO_TEXTURE_NONE;

    hash = hash_u32(hash, (uint32_t)texture);

    for (size_t index = 0U; index < map_data->scenes.count; ++index) {
        const mano_scene_t *scene = &map_data->scenes.items[index];
        hash = hash_text(hash, scene->name);

        hash = hash_u32(
            hash, (uint32_t)lroundf(scene->position[1] / MANO_FLOOR_HEIGHT));
    }

    const int spawn = map_data->has_spawn_scene ? map_data->spawn_scene
                                                : MANO_NO_SPAWN_SCENE_VALUE;

    return hash_u32(hash, (uint32_t)spawn);
}

bool mano_map_canvas_mark_ghosts(const mano_map_t *map_data, float floor_y,
                                 bool *ghosts, size_t ghost_count) {
    if (ghosts == NULL || ghost_count < map_data->scenes.count) {
        return false;
    }

    memset(ghosts, 0, ghost_count * sizeof(*ghosts));
    const size_t count = map_data->scenes.count;

    for (size_t index = 0U; index < count; ++index) {
        if (!mano_map_same_floor(map_data->scenes.items[index].position[1],
                                 floor_y)) {
            continue;
        }

        for (size_t entry = 0U;
             entry < map_data->scenes.items[index].adjacent.count; ++entry) {
            const int target =
                map_data->scenes.items[index].adjacent.items[entry];

            if (target >= 0 && (size_t)target < count &&
                !mano_map_same_floor(
                    map_data->scenes.items[(size_t)target].position[1],
                    floor_y)) {
                ghosts[(size_t)target] = true;
            }
        }
    }

    for (size_t index = 0U; index < count; ++index) {
        if (ghosts[index] ||
            mano_map_same_floor(map_data->scenes.items[index].position[1],
                                floor_y)) {
            continue;
        }

        for (size_t entry = 0U;
             entry < map_data->scenes.items[index].adjacent.count; ++entry) {
            const int target =
                map_data->scenes.items[index].adjacent.items[entry];

            if (target >= 0 && (size_t)target < count &&
                mano_map_same_floor(
                    map_data->scenes.items[(size_t)target].position[1],
                    floor_y)) {
                ghosts[index] = true;
                break;
            }
        }
    }

    return true;
}

static int yaw_step(float yaw) {
    int step = (int)lroundf(yaw * 180.0F / CANVAS_PI / 90.0F) % 4;

    if (step < 0) {
        step += 4;
    }

    return step;
}

static mano_rect_t canvas_box(const mano_canvas_camera_t *camera, float x,
                              float y, float width, float height) {
    return (mano_rect_t){
        .x = camera->origin.x + camera->pan_x + (x * camera->ratio),
        .y = camera->origin.y + camera->pan_y + MANO_EDITOR_MAP_TOP +
             (y * camera->ratio),
        .w = width * camera->ratio,
        .h = height * camera->ratio,
    };
}

void mano_map_canvas_draw_arrow(const mano_frame_t *frame, mano_rect_t box,
                                int step, mano_color_t tint) {
    const int rows = box.h >= 1.0F ? (int)lroundf(box.h) : 1;
    const float row_height = box.h / (float)rows;

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    for (int row = 0; row < rows; ++row) {
        const float position = (float)row;
        const float centre = (position + 0.5F) / (float)rows;
        const float y = box.y + (position * row_height);
        mano_rect_t strip;

        if (step == 1 || step == 3) {
            const float span = box.w * (1.0F - fabsf((centre * 2.0F) - 1.0F));

            strip = (mano_rect_t){.x = step == 1 ? box.x
                                                 : mano_rect_right(box) - span,
                                  .y = y,
                                  .w = span,
                                  .h = row_height};
        } else {
            const float grow = step == 0 ? centre : 1.0F - centre;
            const float span = box.w * grow;

            strip = (mano_rect_t){.x = box.x + ((box.w - span) * 0.5F),
                                  .y = y,
                                  .w = span,
                                  .h = row_height};
        }

        mano_draw_list_fill(draw, strip, tint);
    }
}

static bool same_segment(const mano_link_segment_t *left,
                         const mano_link_segment_t *right) {
    return left->left == right->left && left->top == right->top &&
           left->width == right->width && left->height == right->height &&
           left->faint == right->faint;
}

void mano_map_canvas_sync_lines(const mano_frame_t *frame,
                                mano_map_state_t *view,
                                const mano_link_segment_t *segments,
                                size_t segment_count) {
    bool *matched = calloc(segment_count, sizeof(*matched));

    if (segment_count > 0U && matched == NULL) {
        return;
    }

    for (size_t index = 0U; index < view->line_count; ++index) {
        mano_map_line_fade_t *line = &view->lines[index];
        bool found = false;

        for (size_t other = 0U; other < segment_count; ++other) {
            if (matched[other] ||
                !same_segment(&line->shape, &segments[other])) {
                continue;
            }

            matched[other] = true;
            line->shape = segments[other];
            mano_fade_sync(&line->value, true);
            found = true;
            break;
        }

        if (!found) {
            mano_fade_sync(&line->value, false);
        }

        mano_screen_advance_fade(frame, &line->value);
    }

    size_t kept = 0U;

    for (size_t index = 0U; index < view->line_count; ++index) {
        if (!mano_fade_released(&view->lines[index].value)) {
            view->lines[kept++] = view->lines[index];
        }
    }

    view->line_count = kept;

    for (size_t index = 0U; index < segment_count; ++index) {
        if (matched[index]) {
            continue;
        }

        if (view->line_count == view->line_capacity) {
            const size_t capacity =
                view->line_capacity == 0U ? 8U : view->line_capacity * 2U;

            mano_map_line_fade_t *block =
                realloc(view->lines, capacity * sizeof(*block));

            if (block == NULL) {
                break;
            }

            view->lines = block;
            view->line_capacity = capacity;
        }

        mano_map_line_fade_t *line = &view->lines[view->line_count++];
        memset(line, 0, sizeof(*line));
        line->shape = segments[index];
        line->value = (mano_fade_t){.speed = 5.0F};
        mano_fade_sync(&line->value, true);
    }

    free(matched);
}

void mano_map_canvas_draw_links(const mano_frame_t *frame,
                                const mano_map_state_t *view,
                                const mano_canvas_camera_t *camera) {
    const mano_color_t solid = mano_color_rgb(0x6F6F7AU, 0x99U);
    const mano_color_t faint = mano_color_rgb(0x6F6F7AU, 0x4DU);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    for (size_t index = 0U; index < view->line_count; ++index) {
        const mano_map_line_fade_t *line = &view->lines[index];
        const float opacity = line->value.current * camera->opacity;

        if (opacity <= 0.0F) {
            continue;
        }

        const mano_link_segment_t *shape = &line->shape;

        mano_rect_t box =
            canvas_box(camera, (float)shape->left, (float)shape->top,
                       (float)shape->width, (float)shape->height);

        if (box.w < 1.0F) {
            box.x = mano_rect_center_x(box) - 0.5F;
            box.w = 1.0F;
        }

        if (box.h < 1.0F) {
            box.y = mano_rect_center_y(box) - 0.5F;
            box.h = 1.0F;
        }

        mano_draw_list_fill(
            draw, box,
            mano_color_scaled_alpha(shape->faint ? faint : solid, opacity));
    }
}

void mano_map_canvas_draw_scene_card(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_scene_t *item,
                                     const mano_link_card_t *place,
                                     const mano_canvas_camera_t *camera,
                                     float opacity,
                                     const mano_widget_state_t *interaction) {
    const mano_rect_t content =
        canvas_box(camera, place->x, place->y, place->width, place->height);

    if (content.w <= 0.0F || content.h <= 0.0F) {
        return;
    }

    const float radius = fmaxf(1.0F, MANO_THEME_CARD_RADIUS * camera->ratio);

    const mano_image_t asset =
        item->image != NULL
            ? mano_screen_host_load_image(mano_game_screens_ui(game),
                                          item->image, strlen(item->image))
            : (mano_image_t){
                  .texture = MANO_TEXTURE_NONE, .width = 0, .height = 0};

    const mano_card_geometry_t geometry =
        mano_card_geometry_flush(content, radius);

    const mano_card_face_look_t look = {
        .tint = mano_theme_surface,
        .has_border = false,
        .border = mano_theme_border,
        .image = asset.texture,
        .image_aspect = mano_image_aspect(&asset),
        .fit = MANO_CARD_FIT_COVER,
        .image_dim = 1.0F,
        .opacity = opacity,
    };

    mano_card_surface_draw_face(frame, &geometry, &look);

    const mano_card_feedback_t feedback = {
        .hover = interaction->hover,
        .press = interaction->press,
        .opacity = opacity,
    };

    mano_card_surface_draw_feedback(frame, &geometry, &feedback);

    const float unit = MANO_EDITOR_ZOOM_MAX * camera->ratio;
    const char *name = item->name != NULL ? item->name : "";

    const mano_card_bar_look_t bar = {
        .name = name,
        .name_size = strlen(name),
        .tint = mano_theme_body_text,
        .height = MANO_EDITOR_CARD_LABEL_BAR * unit,
        .font = (int)lroundf(MANO_EDITOR_CARD_LABEL_SIZE * unit),
        .clip = true,
        .opacity = opacity,
    };

    mano_card_surface_draw_bar(frame, &geometry, &bar);

    const float chip_size = MANO_EDITOR_CARD_YAW_CHIP * unit;

    const mano_rect_t chip = {
        .x = mano_rect_right(content) - (MANO_EDITOR_CARD_YAW_RIGHT * unit) -
             chip_size,
        .y = content.y + (MANO_EDITOR_CARD_YAW_TOP * unit),
        .w = chip_size,
        .h = chip_size,
    };

    const mano_corners_t chip_corners =
        mano_uniform_corners(fmaxf(1.0F, CARD_CHIP_RADIUS * camera->ratio));

    const mano_color_t chip_face = mano_color_rgb(0x0B0B10U, 255U);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(
        draw, chip, mano_color_scaled_alpha(chip_face, opacity), chip_corners);

    mano_draw_list_stroke(
        draw, chip, mano_color_scaled_alpha(mano_theme_border_strong, opacity),
        chip_corners, MANO_THEME_STROKE);

    const float arrow_size = chip_size * 0.44F;

    mano_map_canvas_draw_arrow(
        frame,
        (mano_rect_t){.x = chip.x + ((chip.w - arrow_size) * 0.5F),
                      .y = chip.y + ((chip.h - arrow_size) * 0.5F),
                      .w = arrow_size,
                      .h = arrow_size},
        yaw_step(item->yaw),
        mano_color_scaled_alpha(mano_theme_body_text, opacity));
}
