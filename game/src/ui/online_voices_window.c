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
#include "manotete/game/ui/dialog_prompt.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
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

static void draw_delete_all_confirm(mano_frame_t *frame,
                                    mano_online_api_state_t *state) {
    mano_online_voices_modal_t *voices = &state->voices;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "roomClonedVoiceDeleteAll", 24);

    const char *body = mano_locale_tr(mano_locale_instance(),
                                      "roomClonedVoiceDeleteAllConfirm", 31);

    const char *confirm =
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12);

    const mano_dialog_prompt_t prompt = {
        .title = title,
        .title_size = title != NULL ? strlen(title) : 0U,
        .text = body,
        .text_size = body != NULL ? strlen(body) : 0U,
        .confirm = confirm,
        .confirm_size = confirm != NULL ? strlen(confirm) : 0U,
        .danger = true,
        .cancel = true,
    };

    const bool ready =
        voices->confirm_open && mano_fade_revealed(&voices->confirm_fade);

    const mano_dialog_action_t action = mano_dialog_prompt_draw(
        frame, mano_fade_alpha(&voices->confirm_fade), ready, &prompt);

    if (action == MANO_DIALOG_ACTION_NONE || !voices->confirm_open) {
        return;
    }

    voices->confirm_open = false;

    if (action == MANO_DIALOG_ACTION_CONFIRM) {
        queue_operation(state, "", 0U, true, true);
        mano_text_list_destroy(&voices->ids);
        mano_text_list_init(&voices->ids);
    }
}

void mano_online_voices_window_draw_popup(const mano_frame_t *frame,
                                          const mano_game_t *game,
                                          const mano_online_api_state_t *state,
                                          const char *screen,
                                          size_t screen_size,
                                          float list_max_height) {
    (void)game;
    (void)screen;
    (void)screen_size;

    mano_online_voices_modal_t *voices = &state->voices;
    const float opacity = mano_fade_alpha(&voices->fade);
    const bool ready = mano_fade_revealed(&voices->fade);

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

    const mano_dialog_labels_t labels = {
        .confirm = delete_all,
        .confirm_size = strlen(delete_all),
        .cancel = cancel,
        .cancel_size = strlen(cancel),
    };

    const mano_dialog_look_t look = {
        .confirm_primary = true,
        .confirm_danger = true,
        .confirm_enabled = true,
        .opacity = alpha,
    };

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer, labels, look,
        mano_widget_key("online-voices-delete-all",
                        sizeof("online-voices-delete-all") - 1U),
        mano_widget_key("online-voices-cancel", 20));

    const bool ready_now = mano_dialog_window_ready(shell);
    const bool escape = ready_now && mano_screen_consume_escape(frame);

    mano_dialog_window_destroy(shell);

    if (pressed != SIZE_MAX && pressed < voices->ids.count && ready_now) {
        const char *id = voices->ids.items[pressed];
        queue_operation(state, id, strlen(id), true, false);
        mano_text_list_remove_at(&voices->ids, pressed);
        return;
    }

    if (voices->confirm_open || mano_fade_visible(&voices->confirm_fade)) {
        draw_delete_all_confirm(frame, state);
        return;
    }

    if (ready_now && (action == MANO_DIALOG_ACTION_CANCEL || escape)) {
        voices->closing = true;
        voices->confirm_open = false;
        mano_online_modal_fade_cancel_jobs(voices);
    } else if (ready_now && action == MANO_DIALOG_ACTION_CONFIRM) {
        voices->confirm_open = true;
    }
}
