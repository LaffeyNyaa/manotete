#include "manotete/game/ui/online_config_window.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/settings_types.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_models.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/ui_text.h"

static mano_online_config_modal_t *
modal_of(mano_online_api_state_t *state, mano_online_config_dialog_t dialog) {
    switch (dialog) {
    case MANO_ONLINE_CONFIG_DIALOG_TTS:
        return &state->tts;
    case MANO_ONLINE_CONFIG_DIALOG_MT:
        return &state->mt;
    default:
        return &state->bots;
    }
}

static mano_online_stage_t stage_of(mano_online_config_dialog_t dialog) {
    switch (dialog) {
    case MANO_ONLINE_CONFIG_DIALOG_TTS:
        return MANO_ONLINE_STAGE_TTS;
    case MANO_ONLINE_CONFIG_DIALOG_MT:
        return MANO_ONLINE_STAGE_MT;
    default:
        return MANO_ONLINE_STAGE_BOTS;
    }
}

static const char *title_of(mano_online_config_dialog_t dialog) {
    const char *key = "";

    switch (dialog) {
    case MANO_ONLINE_CONFIG_DIALOG_TTS:
        key = "onlineTtsConfigTitle";
        break;
    case MANO_ONLINE_CONFIG_DIALOG_MT:
        key = "onlineMtConfigTitle";
        break;
    default:
        key = "onlineBotsConfigTitle";
        break;
    }

    return mano_locale_tr(mano_locale_instance(), key, strlen(key));
}

static void store_settings(mano_game_t *game,
                           mano_online_config_dialog_t dialog,
                           const mano_online_config_form_t *form) {
    mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL) {
        return;
    }

    const char *provider =
        mano_online_provider_id_at(stage_of(dialog), form->provider_index);

    const mano_text_result_t model = mano_online_model_id_at(
        stage_of(dialog), form->provider_index, form->model_index);

    char **setting_provider = NULL;
    char **setting_model = NULL;
    char **setting_key = NULL;

    switch (dialog) {
    case MANO_ONLINE_CONFIG_DIALOG_TTS:
        setting_provider = &settings->online_tts_provider;
        setting_model = &settings->online_tts_model;
        setting_key = &settings->online_tts_key;
        break;
    case MANO_ONLINE_CONFIG_DIALOG_MT:
        setting_provider = &settings->online_mt_provider;
        setting_model = &settings->online_mt_model;
        setting_key = &settings->online_mt_key;
        break;
    default:
        setting_provider = &settings->bots_provider;
        setting_model = &settings->bots_model;
        setting_key = &settings->bots_key;
        break;
    }

    free(*setting_provider);
    free(*setting_model);
    free(*setting_key);
    *setting_provider = mano_ui_text_duplicate(provider, strlen(provider));

    *setting_model =
        model.status == MANO_OK ? model.text : mano_ui_text_duplicate("", 0U);

    *setting_key = mano_ui_text_duplicate(
        form->key.data != NULL ? form->key.data : "", form->key.size);

    mano_game_save_settings(game);
}

static void open_voices(mano_online_api_state_t *state,
                        const mano_online_config_form_t *form) {
    const char *key = form->key.data != NULL ? form->key.data : "";
    char *copy = mano_ui_text_duplicate(key, strlen(key));

    if (copy == NULL) {
        return;
    }

    free(state->voices.api_key);
    state->voices.api_key = copy;
    state->voices.session++;
    state->voices.open = true;
    state->voices.closing = false;
    mano_fade_reset(&state->voices.fade);
    state->voices.confirm_open = false;
    mano_fade_reset(&state->voices.confirm_fade);
    mano_text_list_destroy(&state->voices.ids);
    mano_text_list_init(&state->voices.ids);
}

void mano_online_config_window_draw_popup(
    const mano_frame_t *frame, const mano_game_t *game,
    const mano_online_api_state_t *state, mano_online_config_dialog_t dialog,
    const char *screen, size_t screen_size, float height, bool tts) {
    (void)screen;
    (void)screen_size;
    (void)tts;

    mano_online_config_modal_t *modal = modal_of(state, dialog);
    const char *title = title_of(dialog);
    const float opacity = mano_fade_alpha(&modal->fade);
    const bool ready = mano_fade_revealed(&modal->fade) && !modal->closing;

    const mano_dialog_shape_t shape = {
        .width = MANO_ONLINE_CONFIG_PANEL_WIDTH,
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
    const float top = content.y + MANO_FORM_ROW_GAP;
    const char *key = modal->key != NULL ? modal->key : "";
    const size_t key_size = strlen(key);
    const size_t capacity = key_size + 1U > 512U ? key_size + 1U : 512U;
    char *key_buffer = malloc(capacity);

    if (key_buffer == NULL) {
        mano_dialog_window_destroy(shell);
        return;
    }

    memcpy(key_buffer, key, key_size);
    key_buffer[key_size] = '\0';

    mano_online_config_form_t form;

    mano_online_config_form_init(
        &form, mano_dropdown_state_index(&modal->provider),
        mano_dropdown_state_index(&modal->model), key, key_size);

    free(form.key.data);
    form.key.data = key_buffer;
    form.key.size = key_size;
    form.key.capacity = capacity;

    const float voices_width = MANO_SCREEN_HEADER_ACTION_MARGIN +
                               MANO_ONLINE_CONFIG_VOICES_BUTTON_PADDING;

    mano_panel_block_t *panels = mano_panel_block_create(frame);

    mano_online_config_fields_draw_form(
        frame, state, content, top, stage_of(dialog), &form, alpha,
        modal->focus_request,
        voices_width + MANO_ONLINE_CONFIG_VOICES_BUTTON_GAP, &modal->provider,
        &modal->model, panels);

    modal->focus_request = false;

    const char *voices_label =
        mano_locale_tr(mano_locale_instance(), "roomClonedVoices", 16);

    const mano_button_style_t button_style = {
        .alpha = alpha,
        .font_size = MANO_THEME_BODY_SIZE,
    };

    const mano_rect_t voices_box = {
        .x = mano_rect_right(content) - voices_width,
        .y = top + MANO_ROW_HEIGHT + MANO_ONLINE_CONFIG_FORM_ROW_GAP,
        .w = voices_width,
        .h = MANO_ROW_HEIGHT,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("online-config-voices",
                            sizeof("online-config-voices") - 1U),
            voices_box, voices_label, strlen(voices_label), &button_style)) {
        open_voices(state, &form);
    }

    mano_panel_block_destroy(panels);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const char *confirm_label =
        mano_locale_tr(mano_locale_instance(), "commonOk", 8);
    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_dialog_labels_t labels = {
        .confirm = confirm_label,
        .confirm_size = strlen(confirm_label),
        .cancel = cancel_label,
        .cancel_size = strlen(cancel_label),
    };

    const mano_dialog_look_t look = {
        .confirm_primary = true,
        .confirm_enabled = true,
        .opacity = alpha,
    };

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer, labels, look,
        mano_widget_key("online-config-confirm", 21),
        mano_widget_key("online-config-cancel",
                        sizeof("online-config-cancel") - 1U));

    const bool ready_now = mano_dialog_window_ready(shell);
    const bool escape = ready_now && mano_screen_consume_escape(frame);

    const bool cancel = mano_dialog_window_ready(shell) &&
                        (action == MANO_DIALOG_ACTION_CANCEL || escape);

    const bool confirm = ready_now && action == MANO_DIALOG_ACTION_CONFIRM;

    mano_dialog_window_destroy(shell);

    const int provider_index = form.provider_index;
    const int model_index = form.model_index;

    char *updated = mano_ui_text_duplicate(
        form.key.data != NULL ? form.key.data : "", form.key.size);

    mano_online_config_form_destroy(&form);
    free(modal->key);
    modal->key = updated;

    if (cancel) {
        modal->closing = true;
        modal->provider.open = false;
        modal->model.open = false;
        return;
    }

    if (confirm) {
        store_settings(game, dialog,
                       &(mano_online_config_form_t){
                           .provider_index = provider_index,
                           .model_index = model_index,
                           .key = {.data = modal->key,
                                   .size = strlen(modal->key),
                                   .capacity = 0U},
                       });

        modal->closing = true;
        modal->provider.open = false;
        modal->model.open = false;
    }
}
