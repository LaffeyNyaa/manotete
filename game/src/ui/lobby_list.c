#include "manotete/game/ui/lobby_list.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/server_list_page.h"
#include "manotete/game/ui/server_rows.h"

bool mano_server_dialogs_open(const mano_join_state_t *view) {
    return mano_fade_alive(&view->add_modal) ||
           mano_fade_alive(&view->delete_modal);
}

void mano_lobby_host_draw_server_rows(const mano_lobby_host_t *host,
                                      const mano_frame_t *frame,
                                      mano_rect_t list_area, float opacity,
                                      bool interactive) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_join_state_t *view = mano_game_join_view(game);
    const mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL) {
        return;
    }

    size_t order_count = 0U;
    size_t *order = mano_server_rows_order(game, &order_count);
    const float step = MANO_SERVER_LIST_ROW_HEIGHT + MANO_SERVER_LIST_ROW_GAP;

    const float list_height = order_count > 0U ? ((float)order_count * step) -
                                                     MANO_SERVER_LIST_ROW_GAP
                                               : 0.0F;

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame),
        mano_widget_key("join-server-scroll",
                        sizeof("join-server-scroll") - 1U),
        list_area, list_height);

    const float row_width =
        mano_scroll_content_width(list_area, list_height) > 0.0F
            ? mano_scroll_content_width(list_area, list_height)
            : list_area.w;

    for (size_t position = 0U; position < order_count; ++position) {
        const size_t index = order[position];

        if (index >= settings->lobby_servers.count) {
            continue;
        }

        const mano_rect_t row = {
            .x = list_area.x,
            .y = list_area.y + 1.0F - offset + ((float)position * step),
            .w = row_width,
            .h = MANO_SERVER_LIST_ROW_HEIGHT,
        };

        if (mano_rect_bottom(row) < list_area.y ||
            row.y > mano_rect_bottom(list_area)) {
            continue;
        }

        mano_server_row_labels_t labels = mano_server_rows_labels(
            game, index, &settings->lobby_servers.items[index]);

        const bool pressed = mano_server_list_page_row_pressed(
            frame, mano_widget_key_index("join-server", 11, index), row,
            &labels, view->selected == index,
            mano_server_rows_incompatible(game, index), opacity);

        mano_server_row_labels_destroy(&labels);

        if (!pressed || !interactive) {
            continue;
        }

        if (view->click_timer > 0.0F && view->has_click_index &&
            view->click_index == index) {
            view->click_timer = 0.0F;
            mano_server_list_page_join_selected(game, view);
        } else {
            view->selected = index;
            view->click_index = index;
            view->has_click_index = true;
            view->click_timer = MANO_SERVER_LIST_DOUBLE_CLICK_WINDOW;
        }
    }

    free(order);

    mano_scroll_widget_area_end(
        mano_frame_scrolling(frame),
        mano_widget_key("join-server-scroll",
                        sizeof("join-server-scroll") - 1U),
        list_area,
        (mano_scroll_view_t){.content_height = list_height, .offset = offset},
        opacity);
}

void mano_lobby_host_draw_server_list(const mano_lobby_host_t *host,
                                      float opacity, bool interactive) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_join_state_t *view = mano_game_join_view(game);
    const mano_settings_t *settings = mano_game_settings(game);
    const mano_rect_t area = mano_screen_page_area(frame);

    const char *labels[4] = {
        mano_locale_tr(mano_locale_instance(), "commonAdd", 9),
        mano_locale_tr(mano_locale_instance(), "commonRefresh", 13),
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12),
        mano_locale_tr(mano_locale_instance(), "serverJoin", 10),
    };

    const mano_button_metrics_t metrics = {
        .size = MANO_THEME_BODY_SIZE,
        .padding = 0.0F,
        .height = MANO_SERVER_LIST_TOOLBAR_HEIGHT,
    };

    const mano_action_group_t group = mano_measure_action_group(
        frame, area, labels, 4U, metrics, MANO_SERVER_LIST_ACTION_GAP,
        MANO_SERVER_LIST_TOOLBAR_HEIGHT);

    const float toolbar_space =
        mano_action_group_band(&group, 4U) + MANO_SERVER_LIST_TOOLBAR_GAP;

    mano_rect_t panel =
        mano_screen_page_body(frame, MANO_SERVER_LIST_PANEL_GAP);

    panel.h -= toolbar_space;

    const mano_panel_look_t look = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), panel, look,
                                       opacity);

    mano_rect_t list_area = mano_rect_inset_uniform(
        panel, MANO_SERVER_LIST_PADDING + MANO_THEME_STROKE);

    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));

    if (lobby != NULL && lobby->message[0] != '\0') {
        mano_screen_label_elided(
            frame,
            (mano_rect_t){.x = list_area.x,
                          .y = list_area.y,
                          .w = list_area.w,
                          .h = MANO_SERVER_LIST_MESSAGE_LINE},
            lobby->message, strlen(lobby->message), MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_error, opacity),
            MANO_TEXT_ALIGN_LEFT);

        list_area.y +=
            MANO_SERVER_LIST_MESSAGE_LINE + MANO_SERVER_LIST_MESSAGE_GAP;

        list_area.h -=
            MANO_SERVER_LIST_MESSAGE_LINE + MANO_SERVER_LIST_MESSAGE_GAP;
    }

    if (settings == NULL || settings->lobby_servers.count == 0U) {
        const char *empty =
            mano_locale_tr(mano_locale_instance(), "serverListEmpty", 15);

        mano_screen_label(
            frame,
            (mano_rect_t){.x = list_area.x,
                          .y = list_area.y,
                          .w = list_area.w,
                          .h = MANO_SERVER_LIST_EMPTY_LINE},
            empty, strlen(empty), MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_LEFT);
    } else {
        if (view->selected >= settings->lobby_servers.count) {
            view->selected = settings->lobby_servers.count - 1U;
        }

        mano_lobby_host_draw_server_rows(host, frame, list_area, opacity,
                                         interactive);
    }

    mano_server_list_page_draw_toolbar(game, area, opacity, interactive);

    if (view->click_timer > 0.0F) {
        view->click_timer -=
            mano_frame_metrics_dt(mano_frame_metrics_of(frame));

        if (view->click_timer < 0.0F) {
            view->click_timer = 0.0F;
        }
    }
}
