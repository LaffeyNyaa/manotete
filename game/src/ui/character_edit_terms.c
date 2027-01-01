#include "manotete/game/ui/character_edit_terms.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/character_edit_terms_modal.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TERMS_PANEL_WIDTH 640.0F
#define TERMS_SIDE_BUTTON_EXTRA 8.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_character_edit_draw_terms_field(
    const mano_game_t *game, const mano_frame_t *frame,
    mano_character_state_t *view, mano_rect_t content,
    const mano_character_edit_metrics_t *metrics) {
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        return;
    }

    const char *label = TR("terms");

    if (label == NULL) {
        label = "";
    }

    const size_t label_size = strlen(label);

    const mano_form_field_row_t row = {
        .area = content,
        .top = metrics->terms_top,
        .share = {0.0F},
        .label = label,
        .label_size = label_size,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t boxes = mano_form_field_row_begin(frame, &row);

    const float width =
        mano_screen_button_width(
            frame, label, label_size,
            (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                    .padding = 12.0F,
                                    .height = MANO_ROW_HEIGHT}) +
        TERMS_SIDE_BUTTON_EXTRA;

    if (!mano_button_widget_button(mano_frame_buttons(frame),
                                   mano_widget_key("char-terms", 10U),
                                   (mano_rect_t){.x = boxes.control.x,
                                                 .y = metrics->terms_top,
                                                 .w = width,
                                                 .h = MANO_ROW_HEIGHT},
                                   label, label_size, NULL)) {
        return;
    }

    mano_character_editor_state_t *editor = mano_game_character_editor(game);

    (void)mano_text_list_clear(&editor->terms_snapshot);

    for (size_t index = 0U; index < entry->terms.count; ++index) {
        const mano_story_term_t *term = &entry->terms.items[index];

        const char *source = term->source != NULL ? term->source : "";
        const char *target = term->target != NULL ? term->target : "";

        (void)mano_text_list_push(&editor->terms_snapshot, source,
                                  strlen(source));

        (void)mano_text_list_push(&editor->terms_snapshot, target,
                                  strlen(target));
    }

    editor->terms_modal_open = true;

    if (view != NULL) {
        view->gender_open = false;
        view->tts_open = false;
    }
}

void mano_character_edit_draw_terms_modal(const mano_game_t *game,
                                          const mano_frame_t *frame,
                                          float opacity, bool interactive) {
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        return;
    }

    const mano_terms_layout_t metrics = mano_character_edit_terms_modal_measure(
        frame, mano_character_term_count(entry));

    const char *title = TR("termsTitle");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){TERMS_PANEL_WIDTH, metrics.list.height,
                              MANO_SCREEN_PAGE_PADDING_Y},
        title, title != NULL ? strlen(title) : 0U, opacity,
        interactive && opacity >= 1.0F);

    if (shell == NULL) {
        return;
    }

    const float alpha = mano_dialog_window_alpha(shell);
    const mano_rect_t content = mano_dialog_window_content(shell);

    const mano_rect_t list_box = {
        content.x,
        content.y + metrics.list.list_y,
        content.w,
        metrics.list.list_height,
    };

    mano_character_edit_terms_modal_draw_header(
        frame, content, &metrics, alpha,
        mano_character_term_count(entry) >= MANO_TERM_CAPACITY, entry);

    mano_character_edit_terms_modal_draw_rows(frame, game, entry, list_box,
                                              &metrics, alpha);

    mano_character_edit_terms_modal_draw_notice(frame, list_box, &metrics,
                                                alpha);

    mano_character_edit_terms_modal_draw_footer(
        frame, game, content, &metrics.list, alpha,
        mano_dialog_window_ready(shell));

    mano_dialog_window_destroy(shell);
}

void mano_character_edit_terms_restore(const mano_game_t *game) {
    const mano_text_list_t *snapshot =
        &mano_game_character_editor(game)->terms_snapshot;

    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        return;
    }

    while (mano_character_term_count(entry) > 0U) {
        (void)mano_character_term_remove(entry, 0U);
    }

    const size_t count = snapshot->count / 2U;

    for (size_t index = 0U; index < count; ++index) {
        mano_story_term_t *term = mano_character_term_add(entry);

        if (term == NULL) {
            break;
        }

        const char *source = snapshot->items[index * 2U];
        const char *target = snapshot->items[index * 2U + 1U];
        char *owned_source = mano_ui_text_duplicate(source, strlen(source));
        char *owned_target = mano_ui_text_duplicate(target, strlen(target));

        if (owned_source == NULL || owned_target == NULL) {
            free(owned_source);
            free(owned_target);
            break;
        }

        free(term->source);
        free(term->target);
        term->source = owned_source;
        term->target = owned_target;
    }
}

void mano_character_edit_close_terms_modal(const mano_game_t *game) {
    if (!mano_game_character_editor(game)->terms_modal_open) {
        return;
    }

    mano_character_edit_terms_restore(game);
    mano_character_t *entry = mano_game_current_character(game);

    if (entry != NULL) {
        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    mano_game_character_editor(game)->terms_modal_open = false;
}

void mano_character_edit_confirm_terms_modal(const mano_game_t *game) {
    if (!mano_game_character_editor(game)->terms_modal_open) {
        return;
    }

    mano_character_t *entry = mano_game_current_character(game);

    if (entry != NULL) {
        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    mano_game_character_editor(game)->terms_modal_open = false;
}
