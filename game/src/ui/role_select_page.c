#include "manotete/game/ui/role_select_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"

static mano_text_style_t summary_style(void) {
    return mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                                MANO_TEXT_ALIGN_LEFT, MANO_ROLE_SUMMARY_LINE,
                                MANO_FONT_FACE_BODY);
}

void mano_role_select_page_draw_summary(mano_frame_t *frame,
                                        const char *room_name,
                                        const char *map_name, unsigned present,
                                        unsigned limit, mano_point_t at) {
    mano_text_result_t players_text = mano_format_room_count(present, limit);

    const char *values[3] = {
        room_name != NULL ? room_name : "",
        map_name != NULL ? map_name : "",
        players_text.text != NULL ? players_text.text : "",
    };

    const mano_text_style_t style = summary_style();
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    mano_text_engine_t *engine = mano_surface_painter_text(painter);
    mano_draw_list_t *draw = mano_surface_painter_draw(painter);

    const float right =
        fminf(at.x + 1240.0F,
              (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame)));

    float x = at.x;

    for (size_t index = 0; index < 3; ++index) {
        if (x >= right) {
            break;
        }

        const mano_rect_t box = {x, at.y, right - x, MANO_ROLE_SUMMARY_LINE};
        const size_t size = strlen(values[index]);
        mano_text_engine_draw(engine, draw, values[index], size, box, &style);

        x += mano_text_engine_measure(engine, values[index], size, &style) +
             MANO_ROLE_SUMMARY_SPACING;
    }

    free(players_text.text);
}

void mano_role_select_page_draw_grid(
    mano_game_t *game, mano_frame_t *frame, mano_role_grid_cache_t *cache,
    const mano_playable_role_list_t *roles,
    const mano_role_select_boxes_t *boxes,
    const mano_role_select_actions_t *actions) {
    const mano_rect_t scroll = boxes->scroll;
    const float frame_inset = MANO_THEME_STROKE + MANO_ROLE_SCROLL_PADDING;
    const float full_width = scroll.w - (frame_inset * 2.0F);

    const mano_card_grid_style_t style = {
        MANO_ROLE_CARD_WIDTH + (MANO_THEME_STROKE * 2.0F),
        MANO_ROLE_CARD_HEIGHT + (MANO_THEME_STROKE * 2.0F),
        MANO_ROLE_CARD_MARGIN,
    };

    const mano_card_grid_layout_t probe =
        mano_cards_measure_grid((mano_rect_t){0.0F, 0.0F, full_width, 0.0F},
                                roles->count, false, &style);

    const float grid_width =
        (probe.height > scroll.h ? scroll.w - 10.0F : scroll.w) -
        (frame_inset * 2.0F);

    const mano_card_grid_layout_t layout =
        mano_cards_measure_grid((mano_rect_t){0.0F, 0.0F, grid_width, 0.0F},
                                roles->count, false, &style);

    const mano_rect_t content = {
        scroll.x + frame_inset,
        scroll.y + frame_inset,
        grid_width,
        scroll.h - (frame_inset * 2.0F),
    };

    const mano_widget_id_t scroll_id =
        mano_widget_key("role-scroll", sizeof("role-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, scroll, layout.height);

    const mano_card_view_list_t *cards =
        mano_role_grid_cache_refresh_cards(cache, game, roles);

    const mano_card_grid_result_t result = mano_cards_draw_grid(
        frame, "role-card", 9,
        (mano_rect_t){content.x, content.y - offset, grid_width, layout.height},
        cards != NULL ? cards->items : NULL, roles->count, "", 0, &style, NULL,
        1.0F);

    if (result.has_pressed && result.pressed < roles->count &&
        actions != NULL && actions->claim != NULL) {
        actions->claim(actions->user, &roles->items[result.pressed]);
    }

    if (roles->count == 0) {
        const char *empty =
            mano_locale_tr(mano_locale_instance(), "roleSelectEmpty", 15);

        const mano_rect_t box = {content.x, content.y + MANO_ROLE_EMPTY_GAP,
                                 content.w, MANO_ROLE_SUMMARY_LINE};

        mano_screen_label(frame, box, empty, empty != NULL ? strlen(empty) : 0,
                          MANO_THEME_BODY_SIZE, mano_theme_secondary,
                          MANO_TEXT_ALIGN_CENTER);
    }

    const mano_scroll_view_t view = {layout.height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, scroll,
                                view, 1.0F);
}

void mano_role_select_page_draw_observer_button(
    mano_game_t *game, mano_frame_t *frame,
    const mano_role_select_boxes_t *boxes,
    const mano_role_select_actions_t *actions, bool leaving) {
    const char *label =
        mano_locale_tr(mano_locale_instance(), "roleSelectObserver", 18);

    const size_t label_size = label != NULL ? strlen(label) : 0;

    const mano_button_metrics_t metrics = {MANO_THEME_BODY_SIZE, 16.0F,
                                           MANO_ROW_HEIGHT};

    const float width = fmaxf(
        260.0F, mano_screen_button_width(frame, label, label_size, metrics));

    const mano_rect_t box = {
        mano_rect_right(boxes->body) - width,
        mano_rect_bottom(boxes->body) - MANO_ROLE_OBSERVER_BUTTON_HEIGHT,
        width,
        MANO_ROLE_OBSERVER_BUTTON_HEIGHT,
    };

    const mano_button_style_t style = {
        false, false, false, MANO_THEME_BODY_SIZE, MANO_TEXT_ALIGN_CENTER,
        1.0F,  1.0F,
    };

    if (!leaving && actions != NULL && actions->observe != NULL &&
        mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-observer", sizeof("role-observer") - 1U), box,
            label, label_size, &style) &&
        actions->observe(actions->user)) {
        mano_game_set_screen(game, MANO_SCREEN_LOADING);
    }
}

void mano_role_select_page_draw_cards(mano_game_t *game, mano_frame_t *frame,
                                      mano_role_grid_cache_t *cache,
                                      const mano_playable_role_list_t *roles,
                                      const mano_role_select_boxes_t *boxes,
                                      const mano_role_select_actions_t *actions,
                                      bool leaving) {
    mano_role_select_page_draw_grid(game, frame, cache, roles, boxes, actions);

    mano_role_select_page_draw_observer_button(game, frame, boxes, actions,
                                               leaving);
}
