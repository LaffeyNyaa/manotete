#include "manotete/game/ui/online_config_fields.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_ONLINE_MAX_OPTIONS 16U

void mano_online_config_form_init(mano_online_config_form_t *form,
                                  int provider_index, int model_index,
                                  const char *key, size_t key_size) {
    form->provider_index = provider_index;
    form->model_index = model_index;
    form->provider_state = NULL;
    form->model_state = NULL;
    memset(&form->key, 0, sizeof(form->key));

    if (key == NULL) {
        key = "";
        key_size = 0U;
    }

    char *copy = mano_ui_text_duplicate(key, key_size);

    if (copy != NULL) {
        form->key.data = copy;
        form->key.size = key_size;
        form->key.capacity = key_size + 1U;
    }
}

void mano_online_config_form_destroy(mano_online_config_form_t *form) {
    free(form->key.data);
    memset(&form->key, 0, sizeof(form->key));
    form->provider_index = 0;
    form->model_index = 0;
    form->provider_state = NULL;
    form->model_state = NULL;
}

static void replace_labels(mano_text_list_t *labels, const char *const *ids,
                           size_t count) {
    mano_text_list_destroy(labels);
    mano_text_list_init(labels);

    const char *prefix = "provider";

    for (size_t index = 0U; index < count; ++index) {
        const char *localized = mano_locale_tr(mano_locale_instance(),
                                               ids[index], strlen(ids[index]));

        const char *text = localized != NULL ? localized : ids[index];
        char buffer[128];

        const int written =
            snprintf(buffer, sizeof(buffer), "%s/%s", prefix, text);

        if (written > 0) {
            const size_t size = (size_t)written < sizeof(buffer)
                                    ? (size_t)written
                                    : sizeof(buffer) - 1U;

            mano_text_list_push(labels, buffer, size);
        }
    }
}

void mano_online_config_fields_sync_labels(mano_online_api_state_t *state) {
    const char *tts[] = {"providerDashscope", "providerFishaudio"};
    const char *mt[] = {"providerDashscope", "providerTokenhub"};

    const char *bots[] = {"providerDashscope", "providerTokenhub",
                          "providerDeepseek"};

    replace_labels(&state->tts_provider_labels, tts, 2U);
    replace_labels(&state->mt_provider_labels, mt, 2U);
    replace_labels(&state->bots_provider_labels, bots, 3U);
    free(state->label_language);

    state->label_language = mano_ui_text_duplicate(
        mano_locale_language(mano_locale_instance()),
        strlen(mano_locale_language(mano_locale_instance())));
}

const mano_text_list_t *
mano_online_config_fields_provider_labels(const mano_online_api_state_t *state,
                                          mano_online_stage_t stage) {
    switch (stage) {
    case MANO_ONLINE_STAGE_TTS:
        return &state->tts_provider_labels;
    case MANO_ONLINE_STAGE_MT:
        return &state->mt_provider_labels;
    default:
        return &state->bots_provider_labels;
    }
}

static void on_provider_pick(int index, void *user) {
    mano_online_config_form_t *form = user;
    form->provider_index = index;
    form->model_index = 0;

    if (form->model_state != NULL) {
        form->model_state->open = false;
        form->model_state->has_selected = true;
        form->model_state->selected = 0U;
    }
}

static void on_model_pick(int index, void *user) {
    mano_online_config_form_t *form = user;
    form->model_index = index;
}

static const char *widget_prefix_of(mano_online_stage_t stage,
                                    const char **key_name) {
    switch (stage) {
    case MANO_ONLINE_STAGE_TTS:
        *key_name = "online-tts-key";
        return "online-tts";
    case MANO_ONLINE_STAGE_MT:
        *key_name = "online-mt-key";
        return "online-mt";
    default:
        *key_name = "online-bots-key";
        return "online-bots";
    }
}

void mano_online_config_fields_draw_form(
    const mano_frame_t *frame, const mano_online_api_state_t *state,
    mano_rect_t content, float top, mano_online_stage_t stage,
    mano_online_config_form_t *form, float opacity, bool focus_request,
    float model_trailing, mano_dropdown_state_t *provider_state,
    mano_dropdown_state_t *model_state, mano_panel_block_t *covered) {
    const char *key_name = "";
    const char *prefix = widget_prefix_of(stage, &key_name);

    form->provider_state = provider_state;
    form->model_state = model_state;

    const mano_text_list_t *labels =
        mano_online_config_fields_provider_labels(state, stage);

    const char *provider_options[MANO_ONLINE_MAX_OPTIONS];

    size_t provider_count = labels->count < MANO_ONLINE_MAX_OPTIONS
                                ? labels->count
                                : MANO_ONLINE_MAX_OPTIONS;

    for (size_t index = 0U; index < provider_count; ++index) {
        provider_options[index] = labels->items[index];
    }

    // The dropdown state lives in the modal, so the panel stays open across
    // frames while this form is rebuilt each frame.
    mano_dropdown_state_sync(provider_state, provider_state->open,
                             form->provider_index, provider_count);
    form->provider_index = mano_dropdown_state_index(provider_state);

    if (form->provider_index < 0) {
        form->provider_index = 0;
    }

    const char *provider_label =
        mano_locale_tr(mano_locale_instance(), "labelProvider", 13);

    const mano_form_field_row_t provider_field = {
        .area = content,
        .top = top,
        .share = {.value = 0.32F},
        .label = provider_label,
        .label_size = strlen(provider_label),
        .opacity = opacity,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t provider_row =
        mano_form_field_row_begin(frame, &provider_field);

    // The provider name does not change between frames, so two adjacent
    // dropdown ids are derived from one prefix and a numeric suffix.
    char id_buffer[64];
    snprintf(id_buffer, sizeof(id_buffer), "%s-provider", prefix);

    const mano_dropdown_field_spec_t provider_spec = {
        .id = mano_widget_key(id_buffer, strlen(id_buffer)),
        .value_box = provider_row.control,
        .options = provider_options,
        .count = provider_count,
        .state = provider_state,
        .on_pick = on_provider_pick,
        .pick_user = form,
        .covered = covered,
        .look = {.enabled = true, .opacity = opacity},
    };

    mano_dropdown_field_draw(frame, &provider_spec);

    const float model_top =
        top + MANO_ROW_HEIGHT + MANO_ONLINE_CONFIG_FORM_ROW_GAP;

    const char *model_label =
        mano_locale_tr(mano_locale_instance(), "labelModel", 10);

    const mano_form_field_row_t model_field = {
        .area = content,
        .top = model_top,
        .share = {.value = 0.32F},
        .label = model_label,
        .label_size = strlen(model_label),
        .opacity = opacity,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t model_row =
        mano_form_field_row_begin(frame, &model_field);

    mano_text_list_t models =
        mano_online_model_ids(stage, form->provider_index);

    const char *model_options[MANO_ONLINE_MAX_OPTIONS];

    size_t model_count = models.count < MANO_ONLINE_MAX_OPTIONS
                             ? models.count
                             : MANO_ONLINE_MAX_OPTIONS;

    for (size_t index = 0U; index < model_count; ++index) {
        model_options[index] = models.items[index];
    }

    mano_dropdown_state_sync(model_state, model_state->open, form->model_index,
                             model_count);
    form->model_index = mano_dropdown_state_index(model_state);

    if (form->model_index < 0) {
        form->model_index = 0;
    }

    const mano_rect_t model_control = {
        .x = model_row.control.x,
        .y = model_row.control.y,
        .w = model_row.control.w > model_trailing + 8.0F
                 ? model_row.control.w - model_trailing - 8.0F
                 : model_row.control.w,
        .h = model_row.control.h,
    };

    snprintf(id_buffer, sizeof(id_buffer), "%s-model", prefix);

    const mano_dropdown_field_spec_t model_spec = {
        .id = mano_widget_key(id_buffer, strlen(id_buffer)),
        .value_box = model_control,
        .options = model_options,
        .count = model_count,
        .state = model_state,
        .on_pick = on_model_pick,
        .pick_user = form,
        .covered = covered,
        .look = {.enabled = true, .opacity = opacity},
    };

    mano_dropdown_field_draw(frame, &model_spec);

    mano_text_list_destroy(&models);

    const float key_top =
        model_top + MANO_ROW_HEIGHT + MANO_ONLINE_CONFIG_FORM_ROW_GAP;

    const char *key_label =
        mano_locale_tr(mano_locale_instance(), "labelApiKey", 11);

    const mano_form_field_row_t key_field = {
        .area = content,
        .top = key_top,
        .share = {.value = 0.32F},
        .label = key_label,
        .label_size = strlen(key_label),
        .opacity = opacity,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t key_row =
        mano_form_field_row_begin(frame, &key_field);

    const mano_widget_id_t key_id = mano_widget_key(key_name, strlen(key_name));

    if (focus_request) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), key_id);
    }

    if (form->key.data == NULL) {
        form->key.data = mano_ui_text_duplicate("", 0U);
        form->key.capacity = form->key.data != NULL ? 1U : 0U;
    }

    if (form->key.data != NULL) {
        const mano_text_input_result_t typed = mano_form_password_field(
            frame, key_id, key_row.control, &form->key, 256U, opacity);

        (void)typed;
    }
}

size_t mano_online_config_fields_draw_voice_list(const mano_frame_t *frame,
                                                 const mano_text_list_t *ids,
                                                 const char *widget_prefix,
                                                 mano_rect_t box,
                                                 float opacity) {
    size_t pressed = SIZE_MAX;

    const char *delete_label =
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12);

    const char *empty =
        mano_locale_tr(mano_locale_instance(), "roomClonedVoiceEmpty", 20);

    if (ids->count == 0U) {
        mano_screen_label(
            frame, box, empty, strlen(empty), MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_LEFT);

        return pressed;
    }

    const mano_button_style_t style = {
        .danger = true,
        .alpha = opacity,
        .font_size = MANO_THEME_SMALL_SIZE,
    };

    const float delete_width = MANO_SCREEN_HEADER_ACTION_MARGIN +
                               MANO_ONLINE_CONFIG_VOICE_DELETE_PADDING;

    for (size_t index = 0U; index < ids->count; ++index) {
        const float y =
            box.y + ((float)index * MANO_ONLINE_CONFIG_VOICE_ROW_PITCH);

        if (y + MANO_ONLINE_CONFIG_VOICE_ROW_HEIGHT > box.y + box.h) {
            break;
        }

        const mano_rect_t row = {
            .x = box.x,
            .y = y,
            .w = box.w,
            .h = MANO_ONLINE_CONFIG_VOICE_ROW_HEIGHT,
        };

        const mano_rect_t label_box = {
            .x = row.x,
            .y = row.y,
            .w = row.w - delete_width - MANO_ONLINE_CONFIG_VOICES_BUTTON_GAP,
            .h = row.h,
        };

        const mano_rect_t button_box = {
            .x = mano_rect_right(row) - delete_width,
            .y = row.y,
            .w = delete_width,
            .h = row.h,
        };

        char id_buffer[96];
        snprintf(id_buffer, sizeof(id_buffer), "%s-del", widget_prefix);

        const mano_widget_id_t button_id =
            mano_widget_key_index(id_buffer, strlen(id_buffer), index);

        mano_screen_label_elided(
            frame, label_box, ids->items[index], strlen(ids->items[index]),
            MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_body_text, opacity),
            MANO_TEXT_ALIGN_LEFT);

        if (mano_button_widget_button(mano_frame_buttons(frame), button_id,
                                      button_box, delete_label,
                                      strlen(delete_label), &style)) {
            pressed = index;
        }
    }

    return pressed;
}
