#include "manotete/game/ui/script_name_dialog.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/ui_text.h"

mano_text_result_t mano_script_name_dialog_localized_message(const char *key,
                                                             const char *name) {
    const mano_locale_t *locale = mano_locale_instance();

    if (name == NULL || name[0] == '\0') {
        const char *text = mano_locale_tr(locale, key, strlen(key));
        const size_t size = text != NULL ? strlen(text) : 0;
        char *copy = mano_ui_text_duplicate(text, size);

        if (copy == NULL) {
            const mano_text_result_t fail = {MANO_ERR_ALLOC, NULL};
            return fail;
        }

        const mano_text_result_t ok = {MANO_OK, copy};
        return ok;
    }

    return mano_locale_format(locale, key, name);
}

float mano_script_name_dialog_height(
    mano_script_name_dialog_options_t options) {
    const float error_block =
        options.has_error
            ? (MANO_SCRIPT_DIALOG_ERROR_HEIGHT + MANO_SCRIPT_DIALOG_FIELD_GAP)
            : 0.0F;

    const float rows = MANO_ROW_HEIGHT * (options.has_map_row ? 2.0F : 1.0F);

    const float row_spacing =
        MANO_FORM_ROW_GAP * (options.has_map_row ? 2.0F : 1.0F);

    return MANO_FORM_DIALOG_CONTENT_TOP + row_spacing + rows + error_block +
           MANO_SCRIPT_DIALOG_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT +
           MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;
}

static void mano_script_name_dialog_confirm_create(mano_game_t *game,
                                                   mano_script_state_t *state) {
    mano_store_t *data = mano_game_data(game);
    const mano_map_list_t *maps = mano_store_maps(data);

    if (maps == NULL || maps->count == 0) {
        return;
    }

    const int map_index = mano_script_state_create_map_index(state);

    if (map_index < 0 || (size_t)map_index >= maps->count) {
        return;
    }

    const mano_text_result_t trimmed =
        mano_name_trim(mano_script_state_create_name(state),
                       strlen(mano_script_state_create_name(state)));

    if (trimmed.status != MANO_OK) {
        return;
    }

    if (strlen(trimmed.text) == 0) {
        free(trimmed.text);

        const mano_text_result_t message =
            mano_script_name_dialog_localized_message("errNameEmpty", "");

        if (message.status == MANO_OK) {
            mano_script_state_set_create_error(state, message.text,
                                               strlen(message.text));

            free(message.text);
        }

        return;
    }

    if (!mano_name_usable(trimmed.text, strlen(trimmed.text))) {
        const mano_text_result_t message =
            mano_script_name_dialog_localized_message("errNameInvalid",
                                                      trimmed.text);

        free(trimmed.text);

        if (message.status == MANO_OK) {
            mano_script_state_set_create_error(state, message.text,
                                               strlen(message.text));

            free(message.text);
        }

        return;
    }

    if (!mano_script_name_available(data, trimmed.text, strlen(trimmed.text),
                                    false, 0)) {
        free(trimmed.text);

        const mano_text_result_t message =
            mano_script_name_dialog_localized_message("scriptErrorNameTaken",
                                                      "");

        if (message.status == MANO_OK) {
            mano_script_state_set_create_error(state, message.text,
                                               strlen(message.text));

            free(message.text);
        }

        return;
    }

    size_t created = 0;

    if (mano_store_script_create(data, trimmed.text, strlen(trimmed.text),
                                 &created) != MANO_OK) {
        free(trimmed.text);
        return;
    }

    free(trimmed.text);

    mano_script_document_t *script = mano_store_script_at(data, created);
    const mano_map_t *bound = mano_store_maps(data)->items + map_index;

    if (script != NULL && bound != NULL) {
        if (bound->id != NULL) {
            free(script->map_id);
            script->map_id = mano_script_strdup(bound->id, strlen(bound->id));
        }

        const bool has_scene = bound->scenes.count > 0;
        const mano_text_result_t scene_name = mano_script_scene_name(script);

        const int scene = mano_script_document_scene_add(
            script, scene_name.text, strlen(scene_name.text), has_scene,
            has_scene ? 0 : 0);

        free(scene_name.text);

        if (scene >= 0) {
            (void)mano_script_document_line_add(script, (size_t)scene, "", 0);
        }

        (void)mano_store_script_save(data, created);
    }

    mano_game_script_editor(game)->script_index =
        mano_store_scripts(data)->count > 0
            ? mano_store_scripts(data)->count - 1U
            : 0;

    mano_fade_sync(mano_script_state_create_modal(state), false);
    mano_script_state_set_create_map_open(state, false);
}

void mano_script_name_dialog_confirm_rename(mano_game_t *game,
                                            mano_script_state_t *state) {
    mano_store_t *data = mano_game_data(game);
    const size_t index = mano_script_state_rename_index(state);
    const mano_script_list_t *scripts = mano_store_scripts(data);

    if (scripts == NULL || index >= scripts->count) {
        mano_fade_sync(mano_script_state_rename_modal(state), false);
        return;
    }

    const char *stored = mano_script_state_rename_name(state);
    const mano_text_result_t trimmed = mano_name_trim(stored, strlen(stored));

    if (trimmed.status != MANO_OK) {
        return;
    }

    const char *reason =
        mano_rename_script(data, index, trimmed.text, strlen(trimmed.text));

    free(trimmed.text);

    if (reason != NULL && reason[0] != '\0') {
        const mano_text_result_t message = mano_form_rename_error_text(
            reason, strlen(reason), stored, strlen(stored));

        if (message.status == MANO_OK) {
            mano_script_state_set_rename_error(state, message.text,
                                               strlen(message.text));

            free(message.text);
        }

        return;
    }

    mano_game_script_editor(game)->script_index = index;
    mano_fade_sync(mano_script_state_rename_modal(state), false);
}

static void mano_script_name_dialog_apply_map_pick(int index, void *user) {
    mano_script_state_t *state = user;
    mano_script_state_set_create_map_index(state, index);
}

void mano_script_name_dialog_draw_rows(mano_game_t *game, mano_frame_t *frame,
                                       mano_script_state_t *state,
                                       mano_rect_t content, float alpha,
                                       bool ready,
                                       mano_text_input_result_t *name_result,
                                       float *error_top) {
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));
    const float name_top = content.y + MANO_FORM_ROW_GAP;
    const mano_row_share_t share = {0.0F};

    const char *name_label =
        mano_locale_tr(mano_locale_instance(), "scriptNameLabel", 15);

    const mano_form_field_row_t name_spec = {
        .area = content,
        .top = name_top,
        .share = share,
        .label = name_label,
        .label_size = strlen(name_label),
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t name_row =
        mano_form_field_row_begin(frame, &name_spec);

    const mano_widget_id_t name_id = mano_widget_key(
        "script-create-input", sizeof("script-create-input") - 1U);

    if (mano_script_state_create_focus(state) && ready) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), name_id);
        mano_script_state_set_create_focus(state, false);
    }

    char *buffer = malloc(MANO_SCRIPT_STATE_TEXT_CAPACITY);

    if (buffer != NULL) {
        const char *stored = mano_script_state_create_name(state);
        const size_t stored_size = strlen(stored);
        memcpy(buffer, stored, stored_size + 1U);

        mano_text_buffer_t text = {
            buffer,
            stored_size,
            MANO_SCRIPT_STATE_TEXT_CAPACITY,
        };

        *name_result = mano_screen_text_field(
            frame, name_id, name_row.control, &text,
            MANO_SCRIPT_STATE_TEXT_CAPACITY - 1U, alpha, MANO_TEXT_CHARSET_ANY);

        mano_script_state_set_create_name(state, text.data, text.size);
        free(text.data);
    } else {
        const mano_text_input_result_t none = {false, false, false};
        *name_result = none;
    }

    if (name_result->changed) {
        mano_script_state_set_create_error(state, "", 0);
    }

    const float map_top =
        name_row.control.y + name_row.control.h + MANO_FORM_ROW_GAP;

    const char *map_label =
        mano_locale_tr(mano_locale_instance(), "scriptMapLabel", 14);

    const mano_form_field_row_t map_spec = {
        .area = content,
        .top = map_top,
        .share = share,
        .label = map_label,
        .label_size = strlen(map_label),
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t map_row =
        mano_form_field_row_begin(frame, &map_spec);

    const size_t count = maps != NULL ? maps->count : 0;
    mano_text_list_t options;
    mano_text_list_init(&options);

    if (count == 0) {
        const char *no_map =
            mano_locale_tr(mano_locale_instance(), "scriptNoMap", 11);

        (void)mano_text_list_push(&options, no_map, strlen(no_map));
    } else {
        for (size_t i = 0; i < count; ++i) {
            const char *name = maps->items[i].name;

            (void)mano_text_list_push(&options, name,
                                      name != NULL ? strlen(name) : 0);
        }
    }

    const char **labels =
        calloc(options.count > 0 ? options.count : 1, sizeof(*labels));

    if (labels != NULL) {
        for (size_t i = 0; i < options.count; ++i) {
            labels[i] = options.items[i];
        }

        bool *open = mano_script_state_create_map_open_ref(state);

        const int selected = mano_script_state_create_map_index(state) > 0
                                 ? mano_script_state_create_map_index(state)
                                 : 0;

        mano_dropdown_state_t dropdown = {
            *open,
            true,
            (size_t)selected,
        };

        mano_panel_block_t *covered = mano_panel_block_create(frame);

        if (covered != NULL) {
            mano_panel_block_cover(covered, dropdown.open, map_row.control,
                                   options.count);
        }

        mano_form_dropdown_field(
            frame,
            mano_widget_key("script-create-map",
                            sizeof("script-create-map") - 1U),
            map_row.control, labels, options.count, &dropdown,
            mano_script_name_dialog_apply_map_pick, state, count > 0, alpha);

        mano_panel_block_destroy(covered);
        *open = dropdown.open;

        mano_script_state_set_create_map_index(
            state, dropdown.has_selected ? (int)dropdown.selected : 0);

        free(labels);
    }

    mano_text_list_destroy(&options);

    *error_top =
        map_row.control.y + map_row.control.h + MANO_SCRIPT_DIALOG_FIELD_GAP;
}

void mano_script_name_dialog_draw_name_error(mano_frame_t *frame,
                                             const char *error, float left,
                                             float top, float width,
                                             float opacity) {
    if (error == NULL || error[0] == '\0') {
        return;
    }

    const mano_rect_t box = {left, top, width, MANO_SCRIPT_DIALOG_ERROR_HEIGHT};

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_error, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_DIALOG_ERROR_HEIGHT,
        MANO_FONT_FACE_BODY);

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), box, error,
                                   strlen(error), &style);
}

void mano_script_name_dialog_apply_create_result(
    mano_frame_t *frame, mano_game_t *game, mano_script_state_t *state,
    mano_dialog_action_t action, bool ready, bool submitted, bool has_maps) {
    if (!ready) {
        return;
    }

    if (has_maps && submitted) {
        action = MANO_DIALOG_ACTION_CONFIRM;
    }

    if (mano_screen_consume_escape(frame)) {
        if (mano_script_state_create_map_open(state)) {
            mano_script_state_set_create_map_open(state, false);
            return;
        }

        action = MANO_DIALOG_ACTION_CANCEL;
    }

    if (action == MANO_DIALOG_ACTION_CANCEL) {
        mano_fade_sync(mano_script_state_create_modal(state), false);
        mano_script_state_set_create_map_open(state, false);
    } else if (action == MANO_DIALOG_ACTION_CONFIRM) {
        mano_script_name_dialog_confirm_create(game, state);
    }
}
