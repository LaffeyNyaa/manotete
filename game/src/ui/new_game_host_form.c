#include "manotete/game/ui/new_game_host_form.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_join.h"

#define MANO_FORM_CONFIG_PADDING 10.0F
#define MANO_FORM_CHECKBOX_INSET 6.0F
#define MANO_FORM_CONTROL_GAP 8.0F
#define MANO_FORM_ONLINE_LABEL_SIZE 14
#define MANO_FORM_MINIMUM_FITTED_SIZE 11

typedef struct mano_font_fit {
    float width;
    int preferred;
    float padding;
} mano_font_fit_t;

static int fitted_font_size(mano_frame_t *frame, const char *text,
                            size_t text_size, mano_font_fit_t fit) {
    const mano_text_style_t style =
        mano_make_text_style(fit.preferred, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const mano_text_engine_t *engine =
        mano_surface_painter_text_const(mano_frame_surfaces_const(frame));

    for (int size = fit.preferred; size > MANO_FORM_MINIMUM_FITTED_SIZE;
         --size) {
        mano_text_style_t probe = style;

        probe.size = size;

        if (mano_text_engine_measure((mano_text_engine_t *)engine, text,
                                     text_size, &probe) +
                (fit.padding * 2.0F) <=
            fit.width) {
            return size;
        }
    }

    return MANO_FORM_MINIMUM_FITTED_SIZE;
}

void mano_new_game_host_form_sync_form(mano_game_t *game,
                                       mano_new_game_state_t *state) {
    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));

    char number[32];

    mano_text_buffer_assign(&state->room_text, lobby->room_name,
                            strlen(lobby->room_name));

    mano_text_buffer_assign(&state->password_text, lobby->admin_password,
                            strlen(lobby->admin_password));

    snprintf(number, sizeof(number), "%d", lobby->capacity);
    mano_text_buffer_assign(&state->capacity_text, number, strlen(number));
    snprintf(number, sizeof(number), "%d", lobby->port);
    mano_text_buffer_assign(&state->port_text, number, strlen(number));
}

void mano_new_game_host_form_store_form(mano_game_t *game,
                                        mano_new_game_state_t *state) {
    const size_t room_size = state->room_text.size < MANO_NAME_CAPACITY - 1U
                                 ? state->room_text.size
                                 : MANO_NAME_CAPACITY - 1U;

    const size_t password_size =
        state->password_text.size < MANO_NAME_CAPACITY - 1U
            ? state->password_text.size
            : MANO_NAME_CAPACITY - 1U;

    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    memcpy(lobby->room_name, state->room_text.data, room_size);
    lobby->room_name[room_size] = '\0';
    memcpy(lobby->admin_password, state->password_text.data, password_size);
    lobby->admin_password[password_size] = '\0';

    int capacity =
        state->capacity_text.data != NULL ? atoi(state->capacity_text.data) : 1;

    if (capacity < 1) {
        capacity = 1;
    } else if (capacity > 32) {
        capacity = 32;
    }

    int port = state->port_text.data != NULL ? atoi(state->port_text.data) : 1;

    if (port < 1) {
        port = 1;
    } else if (port > 65535) {
        port = 65535;
    }

    lobby->capacity = capacity;
    lobby->port = port;
}

static void draw_text_row(mano_frame_t *frame, mano_rect_t area, float top,
                          const char *label_text, size_t label_size,
                          mano_widget_id_t id, mano_text_buffer_t *value,
                          size_t max_length, bool masked,
                          mano_text_charset_t charset) {
    const float label_width = area.w * MANO_NEW_GAME_WIDE_LABEL_SHARE;

    const mano_rect_t label_box = {
        .x = area.x, .y = top, .w = label_width, .h = MANO_ROW_HEIGHT};

    const mano_rect_t control = {
        .x = area.x + label_width,
        .y = top,
        .w = area.w - label_width,
        .h = MANO_ROW_HEIGHT,
    };

    mano_screen_field_label(frame, label_box, label_text, label_size, 1.0F,
                            MANO_SCREEN_FIELD_CAPTION_SHIFT);

    if (masked) {
        // The shared text field paints bullets through `password`; when a
        // caller needs a masked field with the same caret behaviour, the
        // widget's own text input is used with the mask flag.
        mano_text_input_result_t result = mano_text_field_widget_text_input(
            mano_frame_text_fields(frame), id, control, value, max_length, true,
            1.0F, charset);

        (void)result;
    } else {
        (void)mano_text_field_widget_text_input(mano_frame_text_fields(frame),
                                                id, control, value, max_length,
                                                false, 1.0F, charset);
    }
}

static void draw_voice_row(mano_frame_t *frame, const mano_lobby_host_t *host,
                           mano_new_game_state_t *state,
                           mano_online_config_dialog_t dialog,
                           const mano_voice_row_flags_t *flags, float main_x,
                           const mano_voice_row_texts_t *texts,
                           const mano_voice_row_widgets_t *widgets,
                           mano_rect_t area, float top) {
    const float label_width = area.w * MANO_NEW_GAME_WIDE_LABEL_SHARE;

    const mano_rect_t main_box = {
        .x = area.x + main_x,
        .y = top + MANO_FORM_CHECKBOX_INSET,
        .w = MANO_NEW_GAME_CHECKBOX_SIZE,
        .h = MANO_NEW_GAME_CHECKBOX_SIZE,
    };

    mano_screen_field_label(
        frame,
        (mano_rect_t){
            .x = area.x, .y = top, .w = label_width, .h = MANO_ROW_HEIGHT},
        texts->label, texts->label_size, 1.0F, MANO_SCREEN_FIELD_CAPTION_SHIFT);

    const bool main_checked = mano_button_widget_checkbox(
        mano_frame_buttons(frame), widgets->main_id, main_box, flags->checked,
        flags->primary_enabled, 1.0F);

    if (main_checked != flags->checked) {
        mano_lobby_host_toggle_voice_row(host, dialog);
    }

    const float online_left =
        main_x + MANO_NEW_GAME_CHECKBOX_SIZE + MANO_FORM_CONTROL_GAP;

    if (label_width > online_left + MANO_FORM_CONTROL_GAP) {
        const mano_rect_t online_label = {
            .x = area.x + online_left,
            .y = top,
            .w = label_width - online_left - MANO_FORM_CONTROL_GAP,
            .h = MANO_ROW_HEIGHT,
        };

        const mano_text_style_t style = mano_make_text_style(
            MANO_FORM_ONLINE_LABEL_SIZE, mano_theme_secondary,
            MANO_TEXT_ALIGN_RIGHT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            texts->online, texts->online_size, online_label, &style);
    }

    const mano_rect_t online_box = {
        .x = area.x + label_width,
        .y = top + MANO_FORM_CHECKBOX_INSET,
        .w = MANO_NEW_GAME_CHECKBOX_SIZE,
        .h = MANO_NEW_GAME_CHECKBOX_SIZE,
    };

    const bool online_checked = mano_button_widget_checkbox(
        mano_frame_buttons(frame), widgets->online_id, online_box,
        flags->online_checked, flags->online_enabled, 1.0F);

    if (online_checked != flags->online_checked) {
        mano_lobby_host_toggle_voice_online(host, dialog);
    }

    const float config_x = area.x + label_width + MANO_NEW_GAME_CHECKBOX_SIZE +
                           MANO_FORM_CONTROL_GAP;

    const float config_available =
        fmaxf(0.0F, mano_rect_right(area) - config_x);

    const float config_padding_total =
        (MANO_FORM_CONFIG_PADDING + MANO_THEME_STROKE) * 2.0F;

    const int config_size =
        fitted_font_size(frame, texts->config, texts->config_size,
                         (mano_font_fit_t){.width = config_available,
                                           .preferred = MANO_THEME_SMALL_SIZE,
                                           .padding = MANO_FORM_CONFIG_PADDING +
                                                      MANO_THEME_STROKE});

    const mano_text_style_t config_style = mano_make_text_style(
        config_size, mano_theme_body_text, MANO_TEXT_ALIGN_CENTER,
        MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const float config_width =
        fminf(config_available,
              mano_text_engine_measure(
                  mano_surface_painter_text(mano_frame_surfaces(frame)),
                  texts->config, texts->config_size, &config_style) +
                  config_padding_total);

    const mano_button_style_t style = {
        .disabled = !flags->config_enabled,
        .font_size = config_size,
        .alpha = 1.0F,
    };

    if (mano_button_widget_button(mano_frame_buttons(frame), widgets->config_id,
                                  (mano_rect_t){.x = config_x,
                                                .y = top,
                                                .w = fmaxf(1.0F, config_width),
                                                .h = MANO_ROW_HEIGHT},
                                  texts->config, texts->config_size, &style)) {
        mano_lobby_host_open_online_config(host, state, dialog);
    }
}

static void draw_host_voice_rows(mano_frame_t *frame,
                                 const mano_lobby_host_t *host,
                                 mano_new_game_state_t *state,
                                 const mano_voice_row_state_t *rows,
                                 mano_rect_t inner, float top, float main_x) {
    const char *online =
        mano_locale_tr(mano_locale_instance(), "roomUseOnlineApi", 16);

    const char *config =
        mano_locale_tr(mano_locale_instance(), "roomConfigureOnlineApi", 22);

    const size_t online_size = strlen(online);
    const size_t config_size = strlen(config);

    {
        const char *label =
            mano_locale_tr(mano_locale_instance(), "roomTts", 7);

        const mano_voice_row_flags_t flags = {
            .checked = rows->tts_checked,
            .online_checked = rows->tts_online_checked,
            .online_enabled = rows->tts_online_enabled,
            .config_enabled = rows->tts_config_enabled,
            .primary_enabled = true,
        };

        const mano_voice_row_texts_t texts = {
            .label = label,
            .label_size = strlen(label),
            .online = online,
            .online_size = online_size,
            .config = config,
            .config_size = config_size,
        };

        const mano_voice_row_widgets_t widgets = {
            .main_id = mano_widget_key("new-voice", 9),
            .online_id = mano_widget_key("new-voice-online", 16),
            .config_id = mano_widget_key("new-voice-config", 16),
        };

        draw_voice_row(frame, host, state, MANO_ONLINE_CONFIG_DIALOG_TTS,
                       &flags, main_x, &texts, &widgets, inner, top);
    }

    top += MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP;

    {
        const char *label =
            mano_locale_tr(mano_locale_instance(), "roomTtsAutoTranslate", 20);

        const mano_voice_row_flags_t flags = {
            .checked = rows->mt_checked,
            .online_checked = rows->mt_online_checked,
            .online_enabled = rows->mt_online_enabled,
            .config_enabled = rows->mt_config_enabled,
            .primary_enabled = rows->mt_enabled,
        };

        const mano_voice_row_texts_t texts = {
            .label = label,
            .label_size = strlen(label),
            .online = online,
            .online_size = online_size,
            .config = config,
            .config_size = config_size,
        };

        const mano_voice_row_widgets_t widgets = {
            .main_id = mano_widget_key("new-translation", 15),
            .online_id = mano_widget_key("new-translation-online", 22),
            .config_id = mano_widget_key("new-translation-config", 22),
        };

        draw_voice_row(frame, host, state, MANO_ONLINE_CONFIG_DIALOG_MT, &flags,
                       main_x, &texts, &widgets, inner, top);
    }

    top += MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP;

    {
        const char *label =
            mano_locale_tr(mano_locale_instance(), "roomBots", 8);

        const mano_voice_row_flags_t flags = {
            .checked = rows->bots_checked,
            .online_checked = rows->bots_online_checked,
            .online_enabled = rows->bots_online_enabled,
            .config_enabled = rows->bots_config_enabled,
            .primary_enabled = true,
        };

        const mano_voice_row_texts_t texts = {
            .label = label,
            .label_size = strlen(label),
            .online = online,
            .online_size = online_size,
            .config = config,
            .config_size = config_size,
        };

        const mano_voice_row_widgets_t widgets = {
            .main_id = mano_widget_key("new-bots", 8),
            .online_id = mano_widget_key("new-bots-online", 15),
            .config_id = mano_widget_key("new-bots-config", 15),
        };

        draw_voice_row(frame, host, state, MANO_ONLINE_CONFIG_DIALOG_BOTS,
                       &flags, main_x, &texts, &widgets, inner, top);
    }
}

static void draw_host_roles_row(mano_frame_t *frame,
                                const mano_lobby_host_t *host,
                                mano_new_game_state_t *state, mano_rect_t inner,
                                float top, float label_width) {
    const char *list_label =
        mano_locale_tr(mano_locale_instance(), "roomRoleList", 12);

    const size_t list_label_size = strlen(list_label);

    const mano_text_style_t button_text = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_body_text, MANO_TEXT_ALIGN_CENTER,
        MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const float list_width =
        mano_text_engine_measure(
            mano_surface_painter_text(mano_frame_surfaces(frame)), list_label,
            list_label_size, &button_text) +
        ((MANO_NEW_GAME_WIDE_BUTTON_PADDING + MANO_THEME_STROKE) * 2.0F);

    const char *roles_label =
        mano_locale_tr(mano_locale_instance(), "roomHostRoles", 13);

    mano_lobby_state_t *lobby =
        mano_lobby_form_state(mano_game_lobby(mano_lobby_host_owner(host)));

    mano_screen_field_label(
        frame,
        (mano_rect_t){
            .x = inner.x, .y = top, .w = label_width, .h = MANO_ROW_HEIGHT},
        roles_label, strlen(roles_label), 1.0F,
        MANO_SCREEN_FIELD_CAPTION_SHIFT);

    const mano_rect_t roles_box = {
        .x = inner.x + label_width,
        .y = top + MANO_FORM_CHECKBOX_INSET,
        .w = MANO_NEW_GAME_CHECKBOX_SIZE,
        .h = MANO_NEW_GAME_CHECKBOX_SIZE,
    };

    lobby->host_roles = mano_button_widget_checkbox(
        mano_frame_buttons(frame),
        mano_widget_key("new-host-roles", sizeof("new-host-roles") - 1U),
        roles_box, lobby->host_roles, true, 1.0F);

    const mano_button_style_t list_style = {
        .disabled = !lobby->host_roles,
        .font_size = MANO_THEME_SMALL_SIZE,
        .alpha = 1.0F,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("new-role-list", 13),
            (mano_rect_t){.x = inner.x + label_width +
                               MANO_NEW_GAME_CHECKBOX_SIZE +
                               MANO_FORM_CONTROL_GAP,
                          .y = top,
                          .w = list_width,
                          .h = MANO_ROW_HEIGHT},
            list_label, list_label_size, &list_style)) {
        mano_lobby_host_open_role_modal(host, state);
    }
}

void mano_new_game_host_form_draw(mano_frame_t *frame, mano_game_t *game,
                                  mano_new_game_state_t *state,
                                  mano_rect_t panel,
                                  const mano_voice_row_state_t *rows) {
    const mano_rect_t interior =
        mano_rect_inset_uniform(panel, MANO_THEME_STROKE);

    const float form_height =
        MANO_NEW_GAME_FORM_SECTION_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP +
        (8.0F * (MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP)) -
        MANO_NEW_GAME_FORM_ROW_GAP;

    const float scroll_height =
        form_height + (MANO_NEW_GAME_PANEL_PADDING * 2.0F);

    const mano_edge_insets_t pad = {
        .left = MANO_NEW_GAME_PANEL_PADDING,
        .top = MANO_NEW_GAME_PANEL_PADDING,
        .right = MANO_NEW_GAME_PANEL_PADDING,
        .bottom = MANO_NEW_GAME_PANEL_PADDING,
    };

    const mano_rect_t base = mano_rect_inset(interior, pad);

    const float usable_width =
        mano_scroll_content_width(interior, scroll_height);

    const mano_rect_t inner = {
        .x = base.x,
        .y = base.y,
        .w = fmaxf(1.0F, usable_width - (MANO_NEW_GAME_PANEL_PADDING * 2.0F)),
        .h = base.h,
    };

    const mano_widget_id_t id = mano_widget_key("new-form", 8);

    const float offset = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 id, interior, scroll_height);

    float top = inner.y + MANO_NEW_GAME_FORM_SECTION_HEIGHT +
                MANO_NEW_GAME_FORM_ROW_GAP - offset;

    const char *section =
        mano_locale_tr(mano_locale_instance(), "hostSettings", 12);

    mano_screen_label(frame,
                      (mano_rect_t){.x = inner.x,
                                    .y = inner.y - offset,
                                    .w = inner.w,
                                    .h = MANO_NEW_GAME_FORM_SECTION_HEIGHT},
                      section, strlen(section), MANO_THEME_SECTION_SIZE,
                      mano_theme_body_text, MANO_TEXT_ALIGN_LEFT);

    const char *room_label =
        mano_locale_tr(mano_locale_instance(), "roomName", 8);

    const char *capacity_label =
        mano_locale_tr(mano_locale_instance(), "roomPlayerLimit", 15);

    const char *password_label =
        mano_locale_tr(mano_locale_instance(), "roomAdminPassword", 17);

    const char *port_label =
        mano_locale_tr(mano_locale_instance(), "roomUdpPort", 11);

    draw_text_row(frame, inner, top, room_label, strlen(room_label),
                  mano_widget_key("new-room", 8), &state->room_text,
                  MANO_NAME_CAPACITY - 1U, false, MANO_TEXT_CHARSET_ANY);

    top += MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP;

    draw_text_row(frame, inner, top, capacity_label, strlen(capacity_label),
                  mano_widget_key("new-capacity", 12), &state->capacity_text,
                  3U, false, MANO_TEXT_CHARSET_DIGITS);

    top += MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP;

    draw_text_row(frame, inner, top, password_label, strlen(password_label),
                  mano_widget_key("new-password", 12), &state->password_text,
                  MANO_NAME_CAPACITY - 1U, true, MANO_TEXT_CHARSET_ANY);

    top += MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP;

    draw_text_row(frame, inner, top, port_label, strlen(port_label),
                  mano_widget_key("new-port", 8), &state->port_text, 5U, false,
                  MANO_TEXT_CHARSET_DIGITS);

    top += MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP;

    const char *tts_label =
        mano_locale_tr(mano_locale_instance(), "roomTts", 7);

    const char *mt_label =
        mano_locale_tr(mano_locale_instance(), "roomTtsAutoTranslate", 20);

    const char *bots_label =
        mano_locale_tr(mano_locale_instance(), "roomBots", 8);

    const mano_text_style_t voice_label_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_LEFT,
        MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_text_engine_t *engine =
        mano_surface_painter_text_const(mano_frame_surfaces_const(frame));

    float tts_width =
        mano_text_engine_measure((mano_text_engine_t *)engine, tts_label,
                                 strlen(tts_label), &voice_label_style);

    float mt_width =
        mano_text_engine_measure((mano_text_engine_t *)engine, mt_label,
                                 strlen(mt_label), &voice_label_style);

    float bots_width =
        mano_text_engine_measure((mano_text_engine_t *)engine, bots_label,
                                 strlen(bots_label), &voice_label_style);

    const float voice_main_x =
        fmaxf(fmaxf(tts_width, mt_width), bots_width) + MANO_FORM_CONTROL_GAP;

    draw_host_voice_rows(frame, mano_game_lobby_ui(game), state, rows, inner,
                         top, voice_main_x);

    draw_host_roles_row(
        frame, mano_game_lobby_ui(game), state, inner,
        top + (3.0F * (MANO_ROW_HEIGHT + MANO_NEW_GAME_FORM_ROW_GAP)),
        inner.w * MANO_NEW_GAME_WIDE_LABEL_SHARE);

    const mano_scroll_view_t view = {.content_height = scroll_height,
                                     .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), id, interior, view,
                                1.0F);
}
