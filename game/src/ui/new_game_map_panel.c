#include "manotete/game/ui/new_game_map_panel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/new_game_host_form.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

#define MANO_MAP_GRID_GAP 4.0F
#define MANO_MAP_EMPTY_HEIGHT 22.0F

static const mano_card_grid_style_t map_grid_style = {
    .width = MANO_NEW_GAME_MAP_CARD_SIZE,
    .height = MANO_NEW_GAME_MAP_CARD_SIZE,
    .gap = MANO_NEW_GAME_MAP_CARD_GAP,
};

static float maps_content_height(const mano_card_grid_layout_t *grid) {
    return MANO_NEW_GAME_FORM_SECTION_HEIGHT + MANO_MAP_GRID_GAP +
           grid->height + (MANO_NEW_GAME_PANEL_PADDING * 2.0F);
}

void mano_new_game_map_panel_draw(mano_frame_t *frame, mano_game_t *game,
                                  mano_rect_t panel, bool assets_ready,
                                  float opacity) {
    const mano_rect_t interior =
        mano_rect_inset_uniform(panel, MANO_THEME_STROKE);

    const mano_edge_insets_t pad = {
        .left = MANO_NEW_GAME_PANEL_PADDING,
        .top = MANO_NEW_GAME_PANEL_PADDING,
        .right = MANO_NEW_GAME_PANEL_PADDING,
        .bottom = MANO_NEW_GAME_PANEL_PADDING,
    };

    const mano_rect_t base = mano_rect_inset(interior, pad);
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));
    const size_t count = maps != NULL ? maps->count : 0U;

    float grid_width = base.w;

    mano_card_grid_layout_t grid = mano_cards_measure_grid(
        (mano_rect_t){.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F}, count,
        false, &map_grid_style);

    float content_height = maps_content_height(&grid);

    if (mano_scrolls(interior, content_height)) {
        grid_width = fmaxf(1.0F, base.w - MANO_SCROLL_GUTTER);

        grid = mano_cards_measure_grid(
            (mano_rect_t){.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F},
            count, false, &map_grid_style);

        content_height = maps_content_height(&grid);
    }

    const float usable_width =
        mano_scroll_content_width(interior, content_height);

    const mano_rect_t inner = {
        .x = base.x,
        .y = base.y,
        .w = fmaxf(1.0F, usable_width - (MANO_NEW_GAME_PANEL_PADDING * 2.0F)),
        .h = base.h,
    };

    const mano_widget_id_t id = mano_widget_key("new-maps", 8);

    const float offset = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 id, interior, content_height);

    const char *title = mano_locale_tr(mano_locale_instance(), "pickMap", 7);

    mano_screen_label(frame,
                      (mano_rect_t){.x = inner.x,
                                    .y = inner.y - offset,
                                    .w = inner.w,
                                    .h = MANO_NEW_GAME_FORM_SECTION_HEIGHT},
                      title, strlen(title), MANO_THEME_SECTION_SIZE,
                      mano_theme_body_text, MANO_TEXT_ALIGN_LEFT);

    const float hint_top = inner.y + MANO_NEW_GAME_FORM_SECTION_HEIGHT +
                           MANO_MAP_GRID_GAP - offset;

    if (count == 0U) {
        const char *hint =
            mano_locale_tr(mano_locale_instance(), "hintCreateMapFirst", 18);

        mano_screen_label(frame,
                          (mano_rect_t){.x = inner.x,
                                        .y = hint_top,
                                        .w = inner.w,
                                        .h = MANO_MAP_EMPTY_HEIGHT},
                          hint, strlen(hint), MANO_THEME_SMALL_SIZE,
                          mano_theme_secondary, MANO_TEXT_ALIGN_LEFT);
    } else if (!assets_ready) {
        const char *hint =
            mano_locale_tr(mano_locale_instance(), "loadingTitle", 12);

        mano_screen_label(frame,
                          (mano_rect_t){.x = inner.x,
                                        .y = hint_top,
                                        .w = inner.w,
                                        .h = MANO_MAP_EMPTY_HEIGHT},
                          hint, strlen(hint), MANO_THEME_SMALL_SIZE,
                          mano_theme_secondary, MANO_TEXT_ALIGN_LEFT);
    } else {
        mano_card_view_t *cards = calloc(count, sizeof(*cards));

        if (cards != NULL) {
            const mano_lobby_state_t *lobby =
                mano_lobby_form_state_const(mano_game_lobby(game));

            const mano_screen_host_t *host = mano_game_screens_ui(game);

            for (size_t index = 0U; index < count; ++index) {
                const mano_map_t *entry = &maps->items[index];
                const char *thumbnail = entry->thumbnail;

                const mano_image_t cover =
                    thumbnail != NULL
                        ? mano_screen_host_load_image(host, thumbnail,
                                                      strlen(thumbnail))
                        : (mano_image_t){.texture = MANO_TEXTURE_NONE};

                cards[index] = (mano_card_view_t){
                    .name = entry->name,
                    .name_size = strlen(entry->name),
                    .image = cover.texture,
                    .image_aspect = mano_image_aspect(&cover),
                    .fit = MANO_CARD_FIT_COVER,
                    .name_tint = mano_theme_body_text,
                    .selected = lobby != NULL && lobby->map_selected &&
                                lobby->map_index == index,
                };
            }

            const mano_card_grid_result_t result = mano_cards_draw_grid(
                frame, "map-card", 8,
                (mano_rect_t){.x = inner.x,
                              .y = hint_top,
                              .w = grid_width,
                              .h = grid.height},
                cards, count, "", 0U, &map_grid_style, NULL, opacity);

            if (result.has_pressed && lobby != NULL) {
                mano_lobby_state_t *mutable_lobby =
                    mano_lobby_form_state(mano_game_lobby(game));

                mutable_lobby->map_index = result.pressed;
                mutable_lobby->map_selected = true;
            }

            free(cards);
        }
    }

    const mano_scroll_view_t view = {.content_height = content_height,
                                     .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), id, interior, view,
                                1.0F);
}
