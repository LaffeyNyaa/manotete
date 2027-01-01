#include "manotete/game/ui/map_edit_canvas.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/ui/map_canvas_draw.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static uint64_t floor_source_hash(const mano_map_t *map_data) {
    uint64_t hash = 2166136261U;

    for (const char *cursor = map_data->id != NULL ? map_data->id : "";
         *cursor != '\0'; ++cursor) {
        hash = (hash ^ (uint64_t)(unsigned char)*cursor) * 16777619U;
    }

    for (size_t index = 0U; index < map_data->scenes.count; ++index) {
        const uint32_t floor = (uint32_t)lroundf(
            map_data->scenes.items[index].position[1] / MANO_FLOOR_HEIGHT);

        for (size_t byte = 0U; byte < sizeof(floor); ++byte) {
            hash =
                (hash ^ (uint64_t)((floor >> (byte * 8U)) & 0xFFU)) * 16777619U;
        }
    }

    return hash;
}

static bool ensure_buffer(bool **ghosts, size_t *capacity, size_t count) {
    if (count <= *capacity) {
        return true;
    }

    size_t next = *capacity == 0U ? 8U : *capacity * 2U;

    while (next < count) {
        next *= 2U;
    }

    bool *block = realloc(*ghosts, next * sizeof(*block));

    if (block == NULL) {
        return false;
    }

    *ghosts = block;
    *capacity = next;
    return true;
}

static bool ensure_places(mano_link_card_t **places, size_t *capacity,
                          size_t count) {
    if (count <= *capacity) {
        return true;
    }

    size_t next = *capacity == 0U ? 8U : *capacity * 2U;

    while (next < count) {
        next *= 2U;
    }

    mano_link_card_t *block = realloc(*places, next * sizeof(*block));

    if (block == NULL) {
        return false;
    }

    *places = block;
    *capacity = next;
    return true;
}

static bool ensure_cards(mano_map_card_fade_t **cards, size_t *capacity,
                         size_t count) {
    if (count <= *capacity) {
        return true;
    }

    const size_t old = *capacity;
    size_t next = old == 0U ? 8U : old * 2U;

    while (next < count) {
        next *= 2U;
    }

    mano_map_card_fade_t *block = realloc(*cards, next * sizeof(*block));

    if (block == NULL) {
        return false;
    }

    memset(block + old, 0, (next - old) * sizeof(*block));
    *cards = block;
    *capacity = next;
    return true;
}

void mano_map_edit_sync_meta(const mano_game_t *game, mano_map_state_t *view,
                             mano_map_editor_state_t *editor,
                             const mano_map_t *map_data) {
    const uint64_t meta_hash = mano_map_canvas_meta_source_hash(game, map_data);

    if (view->synced_map != editor->map_index || !view->meta_ready ||
        view->meta_hash != meta_hash) {
        view->synced_map = editor->map_index;
        view->meta_ready = true;
        view->meta_hash = meta_hash;

        (void)mano_ui_text_set(
            &view->name, map_data->name != NULL ? map_data->name : "",
            map_data->name != NULL ? strlen(map_data->name) : 0U);

        view->spawn_open = false;
    }

    const uint64_t hash = floor_source_hash(map_data);

    if (view->floor_hash_valid && view->floor_hash == hash &&
        (view->floor_count == 0U || editor->has_floor_y)) {
        return;
    }

    view->floor_hash = hash;
    view->floor_hash_valid = true;
    free(view->floors);
    view->floors = NULL;
    view->floor_count = 0U;
    view->floor_capacity = 0U;

    mano_floor_list_t collected = {0};

    if (mano_map_floors(map_data, &collected) == MANO_OK) {
        view->floors = collected.items;
        view->floor_count = collected.count;
        view->floor_capacity = collected.capacity;
    }

    float wanted = editor->has_floor_y ? editor->floor_y : 0.0F;
    bool has_wanted = editor->has_floor_y;

    if (!has_wanted) {
        has_wanted = mano_map_floor_memory_get(&editor->floor_memory,
                                               map_data->id, &wanted);
    }

    size_t shown = 0U;

    const bool found = mano_game_remembered_floor_index(
        view->floors, view->floor_count, has_wanted, wanted, &shown);

    if (!found) {
        editor->has_floor_y = false;

        (void)mano_map_floor_memory_set(&editor->floor_memory, map_data->id,
                                        0.0F);

        view->floor_open = false;
        return;
    }

    editor->has_floor_y = true;
    editor->floor_y = view->floors[shown];
}

void mano_map_edit_canvas_sync_canvas(const mano_frame_t *frame,
                                      mano_map_state_t *view,
                                      const mano_map_editor_state_t *editor,
                                      const mano_map_t *map_data) {
    const float layout_unit = MANO_EDITOR_MAP_SCALE * MANO_EDITOR_ZOOM_MAX;

    const float card_width =
        MANO_EDITOR_SCENE_CARD_WIDTH * MANO_EDITOR_ZOOM_MAX;

    const float card_height =
        MANO_EDITOR_SCENE_CARD_HEIGHT * MANO_EDITOR_ZOOM_MAX;

    const float storey = editor->has_floor_y ? editor->floor_y : 0.0F;
    const size_t count = map_data->scenes.count;

    if (!ensure_buffer(&view->ghosts, &view->ghost_capacity, count) ||
        !ensure_places(&view->places, &view->place_capacity, count) ||
        !ensure_cards(&view->cards, &view->card_capacity, count)) {
        return;
    }

    view->ghost_count = count;
    (void)mano_map_canvas_mark_ghosts(map_data, storey, view->ghosts, count);
    view->place_count = count;

    for (size_t index = 0U; index < count; ++index) {
        const mano_scene_t *item = &map_data->scenes.items[index];
        mano_link_card_t *place = &view->places[index];

        place->x = item->position[0] * layout_unit;
        place->y = -item->position[2] * layout_unit;
        place->width = card_width;
        place->height = card_height;
        place->ghost = view->ghosts[index];

        place->visible =
            place->ghost || mano_map_same_floor(item->position[1], storey);
    }

    mano_link_request_list_t requests = {0};

    if (!mano_map_link_requests(map_data, storey, view->places, count,
                                &requests)) {
        return;
    }

    mano_link_route_list_t routes = mano_map_route_links(
        view->places, count, requests.items, requests.count);

    mano_link_segment_list_t segments =
        mano_map_build_segments(routes.items, routes.count);

    view->card_count = count;

    for (size_t index = 0U; index < count; ++index) {
        mano_map_card_fade_t *card = &view->cards[index];
        card->place = view->places[index];
        card->value.speed = 5.0F;

        mano_fade_sync(&card->value,
                       card->place.ghost ? true : card->place.visible);

        if (card->place.ghost) {
            card->value.target = 0.4F;
        }

        mano_screen_advance_fade(frame, &card->value);
    }

    mano_map_canvas_sync_lines(frame, view, segments.items, segments.count);

    mano_link_segment_list_destroy(&segments);
    mano_link_route_list_destroy(&routes);
    mano_link_request_list_destroy(&requests);
}

void mano_map_edit_canvas_draw_body(const mano_game_t *game,
                                    const mano_frame_t *frame,
                                    const mano_map_state_t *view,
                                    const mano_map_layout_t *layout,
                                    const mano_canvas_camera_t *camera,
                                    bool assets_ready, bool has_hovered,
                                    size_t hovered, bool card_pressed) {
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    const mano_panel_look_t look = {.face = mano_theme_panel,
                                    .line = mano_theme_border,
                                    .radius = MANO_THEME_PANEL_RADIUS};

    const mano_map_t *map_data = mano_game_current_map(game);

    mano_surface_painter_panel_surface(painter, layout->canvas, look, 1.0F);

    mano_draw_list_push_clip(mano_surface_painter_draw(painter),
                             layout->canvas_inner);

    if (assets_ready && camera->opacity > 0.0F && map_data != NULL) {
        mano_map_canvas_draw_links(frame, view, camera);

        for (size_t index = 0U;
             index < view->card_count && index < map_data->scenes.count;
             ++index) {
            const bool active = has_hovered && hovered == index;

            const mano_widget_id_t id =
                mano_widget_key_index("map-scene-card", 14, index);

            mano_widget_state_t *interaction = mano_frame_state(frame, id);

            const mano_anim_glide_t hover_goal = {
                .target = active ? 1.0F : 0.0F,
                .speed = MANO_HOVER_SPEED,
            };

            const mano_anim_glide_t press_goal = {
                .target = card_pressed && active ? 1.0F : 0.0F,
                .speed = MANO_CARD_PRESS_SPEED,
            };

            (void)mano_frame_approach(frame, &interaction->hover, hover_goal);
            (void)mano_frame_approach(frame, &interaction->press, press_goal);

            const float opacity =
                view->cards[index].value.current * camera->opacity;

            if (opacity <= 0.0F) {
                continue;
            }

            mano_map_canvas_draw_scene_card(
                game, frame, &map_data->scenes.items[index],
                &view->cards[index].place, camera, opacity, interaction);
        }
    }

    mano_draw_list_pop_clip(mano_surface_painter_draw(painter));

    if (!assets_ready || !mano_fade_settled(&view->canvas_fade)) {
        const float alpha = 1.0F - view->canvas_fade.current;
        const char *loading = TR("loadingTitle");

        mano_draw_list_fill(mano_surface_painter_draw(painter),
                            layout->canvas_inner,
                            mano_color_scaled_alpha(mano_theme_panel, alpha));

        mano_screen_label(frame, layout->canvas_inner, loading, strlen(loading),
                          MANO_THEME_BODY_SIZE,
                          mano_color_scaled_alpha(mano_theme_secondary, alpha),
                          MANO_TEXT_ALIGN_CENTER);
    }
}
