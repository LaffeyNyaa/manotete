#include "manotete/game/ui/script_add_dialog.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/ui_text.h"

static void mano_script_add_store_text(mano_text_buffer_t *buffer,
                                       const char *text, size_t size) {
    (void)mano_ui_text_set(buffer, text, size);
}

static int mano_script_add_choice_index(const mano_play_view_state_t *view) {
    const mano_text_list_t *options = &view->script_panel.library_options;

    for (size_t i = 0; i < options->count; ++i) {
        if (strcmp(options->items[i], view->script_panel.add_choice.data) ==
            0) {
            return (int)i;
        }
    }

    return 0;
}

void mano_script_add_dialog_refresh_library_options(
    const mano_play_view_state_t *view, const mano_session_t *session) {
    mano_play_script_panel_state_t *panel = &view->script_panel;

    if (panel->library_options.count == 0 && session != NULL) {
        mano_play_text_list_t library;
        memset(&library, 0, sizeof(library));
        mano_session_script_library(session, &library);

        for (size_t i = 0; i < library.count; ++i) {
            (void)mano_text_list_push(&panel->library_options, library.items[i],
                                      strlen(library.items[i]));
        }
    }

    if (panel->library_options.count == 0) {
        return;
    }

    const int index = mano_script_add_choice_index(view);

    if (panel->add_choice.size == 0) {
        const char *first = panel->library_options.items[(size_t)index];
        mano_script_add_store_text(&panel->add_choice, first, strlen(first));
    }
}

typedef struct mano_script_add_pick_context {
    mano_play_script_panel_state_t *panel;
} mano_script_add_pick_context_t;

static void mano_script_add_on_pick(int index, void *user) {
    mano_script_add_pick_context_t *context = user;
    const mano_text_list_t *options = &context->panel->library_options;

    if (index < 0 || (size_t)index >= options->count) {
        return;
    }

    const char *choice = options->items[(size_t)index];

    mano_script_add_store_text(&context->panel->add_choice, choice,
                               strlen(choice));
}

void mano_script_add_dialog_draw_library_row(const mano_frame_t *frame,
                                             const mano_play_view_state_t *view,
                                             mano_rect_t dropdown_row,
                                             bool ready, float opacity) {
    mano_play_script_panel_state_t *panel = &view->script_panel;
    const mano_text_list_t *options = &panel->library_options;

    if (options->count > 0) {
        const char **labels = malloc(options->count * sizeof(*labels));

        if (labels != NULL) {
            for (size_t i = 0; i < options->count; ++i) {
                labels[i] = options->items[i];
            }

            mano_dropdown_state_t dropdown;
            mano_dropdown_state_sync(&dropdown, panel->dropdown_open,
                                     mano_script_add_choice_index(view),
                                     options->count);
            mano_script_add_pick_context_t context = {panel};

            const mano_dropdown_field_spec_t spec = {
                .id = mano_widget_key("play-script-library", 19U),
                .value_box = dropdown_row,
                .options = labels,
                .count = options->count,
                .state = &dropdown,
                .on_pick = mano_script_add_on_pick,
                .pick_user = &context,
                .look = {.enabled = ready, .opacity = opacity},
            };

            mano_dropdown_field_draw(frame, &spec);

            panel->dropdown_open = dropdown.open;
            free(labels);
        }
    } else {
        const char *empty = mano_script_tr("playScriptLibraryEmpty");

        const mano_text_style_t empty_style = mano_make_text_style(
            MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_LEFT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        mano_surface_painter_draw_text(mano_frame_surfaces(frame), dropdown_row,
                                       empty, strlen(empty), &empty_style);
    }
}

void mano_script_add_dialog_apply_add_result(const mano_frame_t *frame,
                                             const mano_play_view_state_t *view,
                                             const mano_session_t *session,
                                             mano_dialog_action_t action,
                                             bool ready, bool addable) {
    const bool confirmed =
        mano_form_dialog_confirmed(frame, action == MANO_DIALOG_ACTION_CONFIRM);

    const bool cancelled =
        mano_form_dialog_cancelled(frame, action == MANO_DIALOG_ACTION_CANCEL);

    mano_play_script_panel_state_t *panel = &view->script_panel;

    if (cancelled) {
        panel->add_open = false;
        mano_script_add_store_text(&panel->add_choice, "", 0);
        panel->dropdown_open = false;
        mano_text_list_clear(&panel->library_options);
    } else if (confirmed && ready && addable) {
        if (session != NULL) {
            mano_session_submit_script_add(session, panel->add_choice.data,
                                           panel->add_choice.size);
        }

        mano_script_add_store_text(&panel->selected, panel->add_choice.data,
                                   panel->add_choice.size);

        panel->add_open = false;
        panel->dropdown_open = false;
        mano_text_list_clear(&panel->library_options);
        panel->refresh_delay = 0.0F;
    }
}
