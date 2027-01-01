#include "manotete/game/ui/scene_edit_adjacent.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/scene_adjacency.h"
#include "manotete/game/ui/scene_adjacent_panel.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

float mano_scene_edit_adjacent_panel_height(const mano_frame_t *frame,
                                            const mano_scene_t *item,
                                            float width) {
    const size_t count = mano_scene_adjacent_count(item);

    const float rows_height =
        count > 0U ? ((float)(count - 1U) *
                      (MANO_SCENE_ADJACENT_HEIGHT + MANO_SCENE_ADJACENT_GAP)) +
                         MANO_SCENE_ADJACENT_HEIGHT
                   : mano_scene_adjacent_empty_rows_height(frame, width);

    return MANO_FORM_SECTION_HEIGHT +
           fmaxf(MANO_SCENE_EDIT_SECTION_AFTER, MANO_SCENE_ADJACENT_GAP) +
           MANO_SCENE_ADJACENT_HEIGHT + MANO_SCENE_ADJACENT_GAP + rows_height;
}

void mano_scene_edit_close_adjacent_dialog(const mano_game_t *game,
                                           mano_scene_state_t *view) {
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    editor->adjacent_add_open = false;
    editor->adjacent_add_index = 0;
    view->adjacent_dropdown.open = false;
    view->adjacent_dialog_open = false;
    memset(&view->adjacent, 0, sizeof(view->adjacent));
}

void mano_scene_edit_draw_adjacent_panel(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         const mano_scene_state_t *view,
                                         const mano_map_t *map_data,
                                         mano_scene_t *item, mano_rect_t area,
                                         float top) {
    const char *title = TR("sceneAdjacent");
    mano_form_section_title(frame, area, top, title, strlen(title));

    const mano_scene_adjacent_panel_layout_t layout =
        mano_scene_adjacent_measure_panel(frame, area, top);

    mano_map_editor_state_t *editor = mano_game_map_editor(game);

    mano_scene_adjacent_draw_add_controls(frame, editor, view, map_data,
                                          &layout);

    size_t removed_index = 0U;

    const bool has_removed = mano_scene_adjacent_draw_rows(
        frame, view, map_data, item, area, &layout, &removed_index);

    if (mano_scene_adjacent_count(item) == 0U) {
        mano_scene_adjacent_draw_empty(frame, area, layout.rows_top);
    }

    if (mano_drag_list_active(&view->adjacent) &&
        mano_drag_list_dragged(&view->adjacent) <
            mano_scene_adjacent_count(item)) {
        mano_scene_adjacent_draw_held_row(frame, view, map_data, item, area,
                                          &layout);
    }

    mano_scene_adjacent_commit_changes(game, frame, view, map_data, item,
                                       has_removed, removed_index);
}

static void on_adjacent_pick(int index, void *user) {
    mano_map_editor_state_t *editor = user;
    editor->adjacent_add_index = (size_t)index;
}

void mano_scene_edit_draw_adjacent_modal(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         const mano_scene_state_t *view) {
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    mano_map_t *map_data = mano_game_current_map(game);
    const float opacity = mano_modal_alpha(view->adjacent_modal.current);

    if (map_data == NULL || opacity <= 0.0F) {
        return;
    }

    const bool ready = editor->adjacent_add_open && opacity >= 1.0F;

    const float body = MANO_SCENE_ADJACENT_DIALOG_ROW_GAP + MANO_ROW_HEIGHT +
                       MANO_SCENE_ADJACENT_DIALOG_FOOTER_GAP +
                       MANO_THEME_MODAL_FOOTER_HEIGHT;

    const float height = MANO_FORM_DIALOG_CONTENT_TOP + body +
                         MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;

    const char *title = TR("sceneAddAdjacent");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){.width = MANO_SCENE_ADJACENT_DIALOG_WIDTH,
                              .height = height,
                              .margin = MANO_SCENE_ADJACENT_DIALOG_MARGIN},
        title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);
    const float row_top = content.y + MANO_SCENE_ADJACENT_DIALOG_ROW_GAP;

    const char *label = TR("labelScene");
    const char *pick = TR("pickScene");

    const mano_row_boxes_t row = mano_form_field_row_begin(
        frame, &(mano_form_field_row_t){
                   .area = content,
                   .top = row_top,
                   .share = {.value = 0.35F},
                   .label = label,
                   .label_size = strlen(label),
                   .opacity = opacity,
                   .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
               });

    mano_scene_candidates_t candidates = {0};

    if (mano_scene_candidate_indices(map_data, editor->scene_index,
                                     &candidates) != MANO_OK) {
        mano_dialog_window_destroy(shell);
        return;
    }

    const size_t option_count = candidates.count + 1U;
    char **options = calloc(option_count, sizeof(*options));

    if (options == NULL) {
        mano_scene_candidates_destroy(&candidates);
        mano_dialog_window_destroy(shell);
        return;
    }

    options[0] = (char *)pick;

    for (size_t index = 0U; index < candidates.count; ++index) {
        const mano_scene_t *scene =
            mano_map_scene_const_at(map_data, candidates.items[index]);

        options[index + 1U] =
            scene != NULL && scene->name != NULL ? scene->name : (char *)"";
    }

    const size_t selected = editor->adjacent_add_index < option_count
                                ? editor->adjacent_add_index
                                : option_count - 1U;

    mano_dropdown_state_sync(&view->adjacent_dropdown,
                             view->adjacent_dropdown.open, (int)selected,
                             option_count);

    mano_panel_block_t *covered = mano_panel_block_create(frame);

    const mano_dropdown_field_spec_t spec = {
        .id = mano_widget_key("dd-adjacent", 11),
        .value_box = row.control,
        .options = (const char *const *)options,
        .count = option_count,
        .state = &view->adjacent_dropdown,
        .on_pick = on_adjacent_pick,
        .pick_user = editor,
        .covered = covered,
        .look = {.enabled = true, .opacity = opacity},
    };

    mano_dropdown_field_draw(frame, &spec);
    mano_panel_block_destroy(covered);

    const float footer_top =
        row_top + MANO_ROW_HEIGHT + MANO_SCENE_ADJACENT_DIALOG_FOOTER_GAP;

    const char *confirm_label = TR("commonOk");
    const char *cancel_label = TR("commonCancel");

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame,
        (mano_rect_t){.x = content.x,
                      .y = footer_top,
                      .w = content.w,
                      .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
        (mano_dialog_labels_t){.confirm = confirm_label,
                               .confirm_size = strlen(confirm_label),
                               .cancel = cancel_label,
                               .cancel_size = strlen(cancel_label)},
        (mano_dialog_look_t){.confirm_primary = true,
                             .confirm_enabled = editor->adjacent_add_index > 0U,
                             .opacity = opacity},
        mano_widget_key("adjacent-dialog-confirm",
                        sizeof("adjacent-dialog-confirm") - 1U),
        mano_widget_key("adjacent-dialog-cancel",
                        sizeof("adjacent-dialog-cancel") - 1U));

    if (mano_dialog_window_ready(shell)) {
        if (action == MANO_DIALOG_ACTION_CONFIRM ||
            (editor->adjacent_add_index > 0U &&
             mano_screen_consume_enter(frame))) {
            mano_scene_adjacent_confirm_dialog(game, view);
        } else if (action == MANO_DIALOG_ACTION_CANCEL) {
            mano_scene_edit_close_adjacent_dialog(game, view);
        }
    }

    free(options);
    mano_scene_candidates_destroy(&candidates);
    mano_dialog_window_destroy(shell);
}
