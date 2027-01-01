#include "manotete/game/ui/server_list_page.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/scalar.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"

static float min_float(float a, float b) { return a < b ? a : b; }

void mano_server_list_page_refresh(const mano_game_t *game) {
    const mano_settings_t *settings = mano_game_settings(game);
    mano_server_browser_t *browser = mano_game_server_browser(game);

    if (settings == NULL || browser == NULL) {
        return;
    }

    const size_t count = settings->lobby_servers.count;
    const char **addresses = calloc(count, sizeof(*addresses));

    if (addresses == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        addresses[index] = settings->lobby_servers.items[index].address;
    }

    mano_server_browser_refresh(browser, addresses, count);
    free(addresses);
}

void mano_server_list_page_open_add_dialog(mano_join_state_t *view) {
    free(view->add_address.data);
    view->add_address.data = NULL;
    view->add_address.size = 0U;
    view->add_address.capacity = 0U;
    free(view->add_error);
    view->add_error = NULL;
    view->add_focus = true;
    mano_fade_sync(&view->add_modal, true);
}

void mano_server_list_page_open_delete_dialog(const mano_game_t *game,
                                              mano_join_state_t *view) {
    const mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL || view->selected >= settings->lobby_servers.count) {
        return;
    }

    const mano_lobby_server_t *entry =
        &settings->lobby_servers.items[view->selected];

    const char *address = entry->address != NULL ? entry->address : "";
    const char *fallback = mano_server_default_name(settings, view->selected);

    const mano_server_probe_status_t *status =
        mano_server_rows_probe(game, address, strlen(address));

    const char *label =
        status != NULL && status->name != NULL && status->name[0] != '\0'
            ? status->name
            : (fallback != NULL ? fallback : address);

    free(view->delete_text);

    view->delete_text =
        mano_locale_format(mano_locale_instance(), "dialogDeleteServer", label)
            .text;

    free((void *)fallback);
    view->delete_index = view->selected;
    mano_fade_sync(&view->delete_modal, true);
}

void mano_server_list_page_remove_server(const mano_game_t *game,
                                         size_t index) {
    mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL || index >= settings->lobby_servers.count) {
        return;
    }

    free(settings->lobby_servers.items[index].address);
    free(settings->lobby_servers.items[index].name);

    for (size_t pos = index + 1U; pos < settings->lobby_servers.count; ++pos) {
        settings->lobby_servers.items[pos - 1U] =
            settings->lobby_servers.items[pos];
    }

    --settings->lobby_servers.count;
    mano_game_save_settings(game);
    mano_server_list_page_refresh(game);
}

void mano_server_list_page_join_selected(const mano_game_t *game,
                                         const mano_join_state_t *view) {
    const mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL || view->selected >= settings->lobby_servers.count) {
        return;
    }

    const char *address = settings->lobby_servers.items[view->selected].address;

    if (mano_server_rows_incompatible(game, view->selected)) {
        return;
    }

    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));
    const size_t size = strlen(address);

    if (size < MANO_NAME_CAPACITY) {
        memcpy(lobby->join_address, address, size);
        lobby->join_address[size] = '\0';
    }

    if (!mano_game_start_join(game)) {
        mano_server_list_page_refresh(game);
    }
}

bool mano_server_list_page_row_pressed(const mano_frame_t *frame,
                                       mano_widget_id_t id, mano_rect_t box,
                                       const mano_server_row_labels_t *labels,
                                       bool selected, bool incompatible,
                                       float opacity) {
    const mano_row_paint_t paint = mano_list_row_paint(
        frame, id, box,
        (mano_row_look_t){.selected = selected, .enabled = true}, opacity);

    const float blend = paint.blend;
    const float right_edge = box.w + box.x - MANO_SERVER_LIST_ROW_PADDING;

    const float players_column =
        min_float(MANO_SERVER_LIST_PLAYERS_WIDTH,
                  mano_scalar_max_float(54.0F, box.w * 0.2F));

    const float latency_column =
        min_float(MANO_SERVER_LIST_LATENCY_WIDTH,
                  mano_scalar_max_float(90.0F, box.w * 0.32F));

    const float text_width = mano_scalar_max_float(
        48.0F, right_edge - latency_column - players_column -
                   (MANO_SERVER_LIST_COLUMN_GAP * 2.0F) -
                   (box.x + MANO_SERVER_LIST_ROW_PADDING));

    const mano_rect_t name_box = {
        .x = box.x + MANO_SERVER_LIST_ROW_PADDING,
        .y = box.y + MANO_SERVER_LIST_ROW_PADDING_Y,
        .w = text_width,
        .h = MANO_SERVER_LIST_NAME_HEIGHT,
    };

    const mano_rect_t detail_box = {
        .x = name_box.x,
        .y = name_box.y + name_box.h + MANO_SERVER_LIST_DETAIL_GAP,
        .w = text_width,
        .h = MANO_SERVER_LIST_DETAIL_HEIGHT,
    };

    const mano_rect_t latency_box = {
        .x = right_edge - latency_column,
        .y = name_box.y,
        .w = latency_column,
        .h = MANO_SERVER_LIST_NAME_HEIGHT,
    };

    const mano_rect_t players_box = {
        .x = right_edge - latency_column - MANO_SERVER_LIST_COLUMN_GAP -
             players_column,
        .y = detail_box.y,
        .w = players_column,
        .h = MANO_SERVER_LIST_DETAIL_HEIGHT,
    };

    const char *name = labels->name != NULL ? labels->name : "";
    const char *address = labels->address != NULL ? labels->address : "";
    const char *players = labels->players != NULL ? labels->players : "";
    const char *latency = labels->latency != NULL ? labels->latency : "";

    mano_screen_label_elided(
        frame, name_box, name, strlen(name), MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_color_mix(mano_theme_body_text,
                                               mano_theme_body_text_hover,
                                               blend),
                                opacity),
        MANO_TEXT_ALIGN_LEFT);

    mano_screen_label_elided(
        frame, detail_box, address, strlen(address), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT);

    mano_screen_label_elided(
        frame, latency_box, latency, strlen(latency), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(
            incompatible ? mano_theme_error : mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_RIGHT);

    mano_screen_label_elided(
        frame, players_box, players, strlen(players), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_RIGHT);

    return paint.pressed;
}

void mano_server_list_page_draw_toolbar(const mano_game_t *game,
                                        mano_rect_t area, float opacity,
                                        bool interactive) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_join_state_t *view = mano_game_join_view(game);
    const mano_settings_t *settings = mano_game_settings(game);

    const char *labels[4] = {
        mano_locale_tr(mano_locale_instance(), "commonAdd", 9),
        mano_locale_tr(mano_locale_instance(), "commonRefresh", 13),
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12),
        mano_locale_tr(mano_locale_instance(), "serverJoin", 10),
    };

    const mano_widget_id_t ids[4] = {
        mano_widget_key("join-add", 8),
        mano_widget_key("join-refresh", 12),
        mano_widget_key("join-delete", 11),
        mano_widget_key("join-connect", 12),
    };

    const bool empty = settings == NULL || settings->lobby_servers.count == 0U;

    const bool incompatible =
        !empty && mano_server_rows_incompatible(game, view->selected);

    const bool disabled[4] = {false, empty, empty, empty || incompatible};

    const mano_button_metrics_t metrics = {
        .size = MANO_THEME_BODY_SIZE,
        .padding = 0.0F,
        .height = MANO_SERVER_LIST_TOOLBAR_HEIGHT,
    };

    const mano_action_group_t group = mano_measure_action_group(
        frame, area, labels, 4U, metrics, MANO_SERVER_LIST_ACTION_GAP,
        MANO_SERVER_LIST_TOOLBAR_HEIGHT);

    const float top = area.y + area.h - mano_action_group_band(&group, 4U);

    for (size_t index = 0U; index < 4U; ++index) {
        const mano_rect_t box = mano_action_group_cell(
            &group, (mano_point_t){.x = area.x, .y = top}, index);

        const mano_button_style_t style = {
            .primary = index == 3U,
            .disabled = disabled[index] || !interactive,
            .alpha = opacity,
        };

        if (!mano_button_widget_button(mano_frame_buttons(frame), ids[index],
                                       box, labels[index],
                                       strlen(labels[index]), &style) ||
            disabled[index] || !interactive) {
            continue;
        }

        mano_lobby_state_t *lobby =
            mano_lobby_form_state(mano_game_lobby(game));

        switch (index) {
        case 0U:
            lobby->message[0] = '\0';
            mano_server_list_page_open_add_dialog(view);
            break;
        case 1U:
            lobby->message[0] = '\0';
            mano_server_list_page_refresh(game);
            break;
        case 2U:
            lobby->message[0] = '\0';
            mano_server_list_page_open_delete_dialog(game, view);
            break;
        case 3U:
            mano_server_list_page_join_selected(game, view);
            break;
        default:
            break;
        }
    }
}
