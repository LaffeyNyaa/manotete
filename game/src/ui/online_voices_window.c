#include "manotete/game/ui/online_voices_window.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_config_voices.h"
#include "manotete/game/ui/online_modal_fade.h"
#include "manotete/game/ui/screen.h"

static void queue_operation(mano_online_api_state_t *state,
                            const char *voice_id, size_t voice_id_size,
                            bool delete_operation, bool delete_all) {
    const char *key =
        state->voices.api_key != NULL ? state->voices.api_key : "";

    const mano_online_voice_job_target_t target = {
        .api_key = key,
        .api_key_size = strlen(key),
        .voice_id = voice_id,
        .voice_id_size = voice_id_size,
        .delete_operation = delete_operation,
        .delete_all_operation = delete_all,
        .session = state->voices.session,
    };

    mano_online_voice_jobs_submit(&state->voices.jobs, &target);
}

void mano_online_voices_window_draw_popup(
    mano_frame_t *frame, mano_game_t *game, mano_online_api_state_t *state,
    const char *screen, size_t screen_size, float list_max_height) {
    (void)game;
    (void)screen;
    (void)screen_size;

    mano_online_voices_modal_t *voices = &state->voices;
    const float opacity = voices->fade;
    const bool ready = voices->fade >= 1.0F && !voices->closing;

    const float height = MANO_FORM_DIALOG_CONTENT_TOP + list_max_height +
                         MANO_ONLINE_CONFIG_FOOTER_GAP * 2.0F +
                         MANO_THEME_MODAL_FOOTER_HEIGHT +
                         MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "roomClonedVoices", 16);

    const mano_dialog_shape_t shape = {
        .width = MANO_ONLINE_CONFIG_VOICE_PANEL_WIDTH,
        .height = height,
        .margin = MANO_MODAL_MARGIN,
    };

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame, shape, title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const float alpha = mano_dialog_window_alpha(shell);
    const mano_rect_t content = mano_dialog_window_content(shell);
    const float footer_height = MANO_THEME_MODAL_FOOTER_HEIGHT;

    const float list_height =
        content.h - footer_height - MANO_ONLINE_CONFIG_FOOTER_GAP;

    const mano_rect_t list_box = {
        .x = content.x,
        .y = content.y + MANO_FORM_ROW_GAP,
        .w = content.w,
        .h = list_height > 0.0F ? list_height : 0.0F,
    };

    const size_t pressed = mano_online_config_fields_draw_voice_list(
        frame, &voices->ids, "online-voices", list_box, alpha);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const char *delete_all =
        mano_locale_tr(mano_locale_instance(), "roomClonedVoiceDeleteAll", 24);

    const char *cancel =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const float cancel_width = MANO_SCREEN_HEADER_ACTION_MARGIN +
                               MANO_ONLINE_CONFIG_VOICE_CANCEL_PADDING;

    const mano_button_style_t style = {
        .danger = true,
        .alpha = alpha,
    };

    const mano_button_style_t cancel_style = {.alpha = alpha};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("online-voices-delete-all",
                            sizeof("online-voices-delete-all") - 1U),
            (mano_rect_t){.x = footer.x,
                          .y = footer.y,
                          .w = footer.w - cancel_width - 8.0F,
                          .h = footer_height},
            delete_all, strlen(delete_all), &style)) {
        voices->confirm_open = true;
    }

    const bool cancel_pressed = mano_button_widget_button(
        mano_frame_buttons(frame), mano_widget_key("online-voices-cancel", 20),
        (mano_rect_t){.x = mano_rect_right(footer) - cancel_width,
                      .y = footer.y,
                      .w = cancel_width,
                      .h = footer_height},
        cancel, strlen(cancel), &cancel_style);

    const bool escape =
        mano_dialog_window_ready(shell) && mano_screen_consume_escape(frame);

    const bool ready_now = mano_dialog_window_ready(shell);

    mano_dialog_window_destroy(shell);

    if (pressed != SIZE_MAX && pressed < voices->ids.count && ready_now) {
        const char *id = voices->ids.items[pressed];
        queue_operation(state, id, strlen(id), true, false);
        mano_text_list_remove_at(&voices->ids, pressed);
        return;
    }

    if (voices->confirm_open && voices->confirm_fade >= 1.0F) {
        const char *title_key = mano_locale_tr(mano_locale_instance(),
                                               "roomClonedVoiceDeleteAll", 24);

        const char *body = mano_locale_tr(
            mano_locale_instance(), "roomClonedVoiceDeleteAllConfirm", 31);

        const bool confirm = mano_form_dialog_confirmed(frame, false);
        const bool reject = mano_form_dialog_cancelled(frame, false);

        if (confirm || reject) {
            voices->confirm_open = false;

            if (confirm) {
                queue_operation(state, "", 0U, true, true);
                mano_text_list_destroy(&voices->ids);
                mano_text_list_init(&voices->ids);
            }
        }

        (void)title_key;
        (void)body;
        return;
    }

    if (ready_now && (cancel_pressed || escape)) {
        voices->closing = true;
        voices->confirm_open = false;
        mano_online_modal_fade_cancel_jobs(voices);
    }
}
