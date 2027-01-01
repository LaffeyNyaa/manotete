#include "manotete/game/ui/script_list_page.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/script/package.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_list_modals.h"

bool mano_script_list_page_draw_script_row(const mano_frame_t *frame,
                                           mano_widget_id_t id, mano_rect_t box,
                                           const char *text, bool selected) {
    const mano_row_look_t look = {selected, true};

    const mano_row_paint_t paint =
        mano_list_row_paint(frame, id, box, look, 1.0F);

    const mano_rect_t text_box = {
        box.x + MANO_SCRIPT_LIST_ROW_TEXT_PADDING,
        box.y,
        box.w - (MANO_SCRIPT_LIST_ROW_TEXT_PADDING * 2.0F),
        box.h,
    };

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_mix(mano_theme_body_text, mano_theme_body_text_hover,
                       paint.blend),
        MANO_TEXT_ALIGN_LEFT, box.h, MANO_FONT_FACE_BODY);

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), text_box, text,
                                   text != NULL ? strlen(text) : 0, &style);

    return paint.pressed;
}

void mano_script_list_page_clamp_selection(const mano_game_t *game) {
    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    const size_t count = scripts != NULL ? scripts->count : 0;

    if (count == 0) {
        mano_game_script_editor(game)->script_index = 0;
        return;
    }

    if (mano_game_script_editor(game)->script_index >= count) {
        mano_game_script_editor(game)->script_index = count - 1U;
    }
}

void mano_script_list_page_duplicate_script(const mano_game_t *game) {
    mano_store_t *data = mano_game_data(game);
    const mano_script_list_t *scripts = mano_store_scripts(data);
    const size_t index = mano_game_script_editor(game)->script_index;

    if (scripts == NULL || index >= scripts->count) {
        return;
    }

    const mano_script_document_t *source = scripts->items + index;

    const mano_text_result_t trimmed = mano_name_trim(
        source->name, source->name != NULL ? strlen(source->name) : 0);

    if (trimmed.status != MANO_OK) {
        return;
    }

    const char *label = mano_locale_tr(mano_locale_instance(), "scriptNew", 9);

    const char *trimmed_text =
        trimmed.text != NULL && trimmed.text[0] != '\0' ? trimmed.text : label;

    char *base = mano_script_strdup(
        trimmed_text, trimmed_text != NULL ? strlen(trimmed_text) : 0);

    free(trimmed.text);

    if (base == NULL) {
        return;
    }

    const size_t base_size = strlen(base);

    mano_text_result_t name = mano_name_fit(base, base_size, 0);

    if (name.status != MANO_OK) {
        free(base);
        return;
    }

    for (size_t suffix = 2; !mano_script_name_available(
             data, name.text, strlen(name.text), false, 0);
         ++suffix) {
        char tail[32];
        const int written = snprintf(tail, sizeof(tail), " %zu", suffix);
        const size_t tail_size = written > 0 ? (size_t)written : 0;

        const mano_text_result_t fitted =
            mano_name_fit(base, base_size, tail_size);

        if (fitted.status != MANO_OK) {
            free(name.text);
            free(base);
            return;
        }

        const size_t fitted_size = strlen(fitted.text);
        char *combined = malloc(fitted_size + tail_size + 1U);

        if (combined == NULL) {
            free(fitted.text);
            free(name.text);
            free(base);
            return;
        }

        memcpy(combined, fitted.text, fitted_size);
        memcpy(combined + fitted_size, tail, tail_size);
        combined[fitted_size + tail_size] = '\0';
        free(fitted.text);
        free(name.text);
        name.text = combined;
    }

    free(base);

    // Clone before creating: appending the new script may reallocate the
    // store's script list and invalidate every pointer into it.
    mano_script_document_t cloned = {0};

    if (mano_script_document_clone(source, &cloned) != MANO_OK) {
        free(name.text);
        return;
    }

    size_t created = 0;

    const mano_status_t status =
        mano_store_script_create(data, name.text, strlen(name.text), &created);

    free(name.text);

    if (status != MANO_OK) {
        mano_script_document_destroy(&cloned);
        return;
    }

    mano_script_document_t *copy = mano_store_script_at(data, created);

    if (copy != NULL) {
        mano_script_document_t old_scenes = {0};
        old_scenes.scenes = copy->scenes;
        mano_script_document_destroy(&old_scenes);
        copy->scenes = cloned.scenes;
        cloned.scenes.items = NULL;
        cloned.scenes.count = 0;
        cloned.scenes.capacity = 0;
        free(copy->map_id);
        copy->map_id = cloned.map_id;
        cloned.map_id = NULL;
        (void)mano_store_script_save(data, created);
    }

    mano_script_document_destroy(&cloned);
    const mano_script_list_t *after = mano_store_scripts(data);

    mano_game_script_editor(game)->script_index =
        after->count > 0 ? after->count - 1U : 0;
}

void mano_script_list_page_open_script(const mano_game_t *game) {
    const size_t index = mano_game_script_editor(game)->script_index;

    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    if (scripts != NULL && index < scripts->count) {
        mano_script_editor_host_enter_edit(mano_game_script_ui(game), index);
    }
}

void mano_script_list_page_draw_actions(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_script_state_t *state) {
    const mano_rect_t area = mano_screen_page_area(frame);
    const float total = MANO_SCRIPT_LIST_ACTIONS_HEIGHT;
    const mano_locale_t *locale = mano_locale_instance();

    const char *labels[7] = {
        mano_locale_tr(locale, "commonAdd", 9),
        mano_locale_tr(locale, "commonDelete", 12),
        mano_locale_tr(locale, "scriptActionRename", 18),
        mano_locale_tr(locale, "scriptActionDuplicate", 21),
        mano_locale_tr(locale, "scriptActionImport", 18),
        mano_locale_tr(locale, "scriptActionExport", 18),
        mano_locale_tr(locale, "scriptActionOpen", 16),
    };

    const bool available = mano_store_scripts(mano_game_data(game)) != NULL &&
                           mano_store_scripts(mano_game_data(game))->count > 0;

    const float width = (area.w - (MANO_SCRIPT_LIST_ACTION_GAP * 6.0F)) / 7.0F;
    const float top = area.y + area.h - total;

    for (size_t index = 0; index < 7; ++index) {
        mano_button_style_t style = {0};
        style.font_size = 18;
        style.alpha = 1.0F;
        style.primary = index == 6;
        style.disabled = !available && index != 0 && index != 4;

        const mano_rect_t box = {
            area.x + ((float)index * (width + MANO_SCRIPT_LIST_ACTION_GAP)),
            top,
            width,
            total,
        };

        if (!mano_button_widget_button(mano_frame_buttons(frame),
                                       mano_widget_key("script-action", index),
                                       box, labels[index],
                                       strlen(labels[index]), &style)) {
            continue;
        }

        switch (index) {
        case 0:
            mano_script_list_modals_request_create(state);
            break;
        case 1:
            if (available) {
                mano_fade_sync(mano_script_state_delete_modal(state), true);
            }

            break;
        case 2:
            mano_script_editor_host_request_rename(mano_game_script_ui(game),
                                                   state);

            break;
        case 3:
            mano_script_list_page_duplicate_script(game);
            break;
        case 4:
            mano_dialog_host_open_dialog(
                mano_game_dialogs(game), MANO_DIALOG_KIND_SCRIPT_IMPORT,
                "scriptPackageFilter", sizeof("scriptPackageFilter") - 1U,
                "manotetescript", sizeof("manotetescript") - 1U);

            break;

        case 5: {
            char *suggested = NULL;

            const mano_script_list_t *scripts =
                mano_store_scripts(mano_game_data(game));

            if (scripts != NULL &&
                mano_game_script_editor(game)->script_index < scripts->count) {
                const mano_script_document_t *entry =
                    scripts->items +
                    mano_game_script_editor(game)->script_index;

                const mano_text_result_t filename =
                    mano_game_package_export_filename(
                        entry->name, entry->id, MANO_SCRIPT_PACKAGE_EXTENSION);

                if (filename.status == MANO_OK) {
                    suggested = filename.text;
                }
            }

            mano_dialog_host_open_save_dialog(
                mano_game_dialogs(game), MANO_DIALOG_KIND_SCRIPT_EXPORT,
                "scriptPackageFilter", sizeof("scriptPackageFilter") - 1U,
                "manotetescript", sizeof("manotetescript") - 1U, suggested,
                suggested != NULL ? strlen(suggested) : 0);

            free(suggested);
            break;
        }
        case 6:
            mano_script_list_page_open_script(game);
            break;
        default:
            break;
        }
    }
}
