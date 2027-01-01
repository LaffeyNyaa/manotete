#include "manotete/game/ui/new_game_roles.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_join.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_ROLE_MODAL_WIDTH 420.0F
#define MANO_ROLE_ADD_DIALOG_WIDTH 340.0F
#define MANO_ROLE_ROW_PITCH 40.0F
#define MANO_ROLE_EMPTY_HEIGHT 36.0F
#define MANO_ROLE_HEADER_HEIGHT 32.0F
#define MANO_ROLE_FIRST_GAP 8.0F
#define MANO_ROLE_FOOTER_GAP 12.0F
#define MANO_ROLE_ACTION_SPACE 80.0F
#define MANO_ROLE_ADD_BUTTON_PADDING 14.0F

static void release_role_add_modal(mano_new_game_state_t *state) {
    state->role_add_open = false;
    state->role_add_choice = (mano_dropdown_state_t){0};
    mano_fade_reset(&state->role_add_modal);
}

static void release_role_list_modal(mano_game_t *game,
                                    mano_new_game_state_t *state) {
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    if (state->role_list_cancelled) {
        mano_lobby_host_role_list_destroy(&lobby->prepared_roles);

        (void)mano_lobby_host_role_list_copy(&lobby->prepared_roles,
                                             lobby->prepared_snapshot.items,
                                             lobby->prepared_snapshot.count);
    }

    lobby->role_list_open = false;
    state->role_list_cancelled = false;
    mano_fade_reset(&state->role_list_modal);
}

void mano_lobby_host_prune_missing_roles(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    const mano_store_t *data = mano_game_data(game);
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));
    size_t kept = 0U;

    if (data == NULL || lobby == NULL) {
        return;
    }

    const mano_character_list_t *characters = mano_store_characters(data);

    for (size_t index = 0U; index < lobby->prepared_roles.count; ++index) {
        const char *id = lobby->prepared_roles.items[index].character_id;
        bool found = false;

        for (size_t character = 0U; character < characters->count;
             ++character) {
            if (id != NULL &&
                strcmp(id, characters->items[character].id) == 0) {
                found = true;
                break;
            }
        }

        if (found) {
            if (kept != index) {
                lobby->prepared_roles.items[kept] =
                    lobby->prepared_roles.items[index];
            }

            ++kept;
        } else {
            free(lobby->prepared_roles.items[index].character_id);
        }
    }

    lobby->prepared_roles.count = kept;
}

void mano_lobby_host_open_role_modal(const mano_lobby_host_t *host,
                                     mano_new_game_state_t *state) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    mano_lobby_host_role_list_destroy(&lobby->prepared_snapshot);

    (void)mano_lobby_host_role_list_copy(&lobby->prepared_snapshot,
                                         lobby->prepared_roles.items,
                                         lobby->prepared_roles.count);

    state->role_list_cancelled = false;
    release_role_add_modal(state);
    mano_fade_reset(&state->role_list_modal);
    mano_fade_sync(&state->role_list_modal, true);
    lobby->role_list_open = true;
}

void mano_lobby_host_cancel_role_modal(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    if (lobby == NULL || !lobby->role_list_open) {
        return;
    }

    mano_new_game_state_t *state = mano_game_new_view(game);

    if (state == NULL) {
        mano_lobby_host_role_list_destroy(&lobby->prepared_roles);

        (void)mano_lobby_host_role_list_copy(&lobby->prepared_roles,
                                             lobby->prepared_snapshot.items,
                                             lobby->prepared_snapshot.count);

        lobby->role_list_open = false;
        return;
    }

    if (state->role_list_modal.target <= 0.0F) {
        return;
    }

    state->role_list_cancelled = true;
    release_role_add_modal(state);
    mano_fade_sync(&state->role_list_modal, false);
}

void mano_lobby_host_confirm_role_modal(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    if (lobby == NULL || !lobby->role_list_open) {
        return;
    }

    mano_new_game_state_t *state = mano_game_new_view(game);

    if (state != NULL) {
        release_role_add_modal(state);
        mano_fade_sync(&state->role_list_modal, false);
    } else {
        lobby->role_list_open = false;
    }

    mano_game_save_settings(game);
}

void mano_new_game_roles_close_role_add_modal(mano_new_game_state_t *state) {
    if (!state->role_add_open) {
        return;
    }

    state->role_add_open = false;
    state->role_add_choice.open = false;
    mano_fade_sync(&state->role_add_modal, false);
}

static bool listed_role(const mano_lobby_state_t *lobby, const char *id) {
    if (id == NULL) {
        return false;
    }

    for (size_t index = 0U; index < lobby->prepared_roles.count; ++index) {
        const char *candidate = lobby->prepared_roles.items[index].character_id;

        if (candidate != NULL && strcmp(candidate, id) == 0) {
            return true;
        }
    }

    return false;
}

static size_t collect_candidates(const mano_lobby_state_t *lobby,
                                 const mano_character_list_t *characters,
                                 size_t *out, size_t capacity) {
    size_t found = 0U;

    for (size_t index = 0U; index < characters->count && found < capacity;
         ++index) {
        if (!listed_role(lobby, characters->items[index].id)) {
            out[found++] = index;
        }
    }

    return found;
}

static void draw_role_row(mano_frame_t *frame, const mano_lobby_state_t *lobby,
                          size_t index, mano_rect_t box, float opacity,
                          size_t *out_remove) {
    const mano_lobby_host_role_t *role = &lobby->prepared_roles.items[index];
    const char *name = role->character_id != NULL ? role->character_id : "";

    const mano_button_style_t name_style = {
        .disabled = true,
        .font_size = MANO_THEME_SMALL_SIZE,
        .alpha = opacity,
    };

    (void)mano_button_widget_button(
        mano_frame_buttons(frame), mano_widget_key_index("role-name", 9, index),
        (mano_rect_t){.x = box.x, .y = box.y, .w = box.w - 80.0F, .h = box.h},
        name, strlen(name), &name_style);

    const char *unique =
        role->unique ? mano_locale_tr(mano_locale_instance(), "commonYes", 9)
                     : mano_locale_tr(mano_locale_instance(), "commonNo", 8);

    (void)mano_button_widget_button(
        mano_frame_buttons(frame),
        mano_widget_key_index("role-unique", 11, index),
        (mano_rect_t){.x = mano_rect_right(box) - 76.0F,
                      .y = box.y,
                      .w = 36.0F,
                      .h = box.h},
        unique, strlen(unique), &name_style);

    const char *remove =
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12);

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key_index("role-remove", 11, index),
            (mano_rect_t){.x = mano_rect_right(box) - 38.0F,
                          .y = box.y,
                          .w = 36.0F,
                          .h = box.h},
            remove, strlen(remove),
            &(mano_button_style_t){.danger = true, .alpha = opacity})) {
        *out_remove = index;
    }
}

static float add_button_width(mano_frame_t *frame, const char *label,
                              size_t label_size) {
    const mano_text_style_t add_text = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_body_text, MANO_TEXT_ALIGN_CENTER,
        MANO_ROLE_HEADER_HEIGHT, MANO_FONT_FACE_BODY);

    return mano_text_engine_measure(
               mano_surface_painter_text(mano_frame_surfaces(frame)), label,
               label_size, &add_text) +
           ((MANO_ROLE_ADD_BUTTON_PADDING + MANO_THEME_STROKE) * 2.0F);
}

static void draw_role_list_header(mano_frame_t *frame,
                                  const mano_lobby_state_t *lobby,
                                  mano_new_game_state_t *state,
                                  const mano_character_list_t *characters,
                                  mano_rect_t content, float opacity,
                                  bool ready) {
    const float header_top = content.y;

    const char *add_label =
        mano_locale_tr(mano_locale_instance(), "commonAdd", 9);

    const size_t add_size = add_label != NULL ? strlen(add_label) : 0U;
    const float add_width = add_button_width(frame, add_label, add_size);

    const float name_width =
        fmaxf(1.0F, content.w - MANO_ROLE_ACTION_SPACE - add_width - 12.0F);

    const char *character_label =
        mano_locale_tr(mano_locale_instance(), "roleListCharacter", 17);

    const char *unique_label =
        mano_locale_tr(mano_locale_instance(), "roleListUnique", 14);

    mano_screen_label_elided(
        frame,
        (mano_rect_t){content.x, header_top, name_width,
                      MANO_ROLE_HEADER_HEIGHT},
        character_label, character_label != NULL ? strlen(character_label) : 0,
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT);

    mano_screen_label_elided(
        frame,
        (mano_rect_t){content.x + name_width, header_top,
                      content.w - name_width - add_width - 12.0F,
                      MANO_ROLE_HEADER_HEIGHT},
        unique_label, unique_label != NULL ? strlen(unique_label) : 0,
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_CENTER);

    size_t *candidates = characters != NULL && characters->count > 0U
                             ? malloc(characters->count * sizeof(*candidates))
                             : NULL;

    const size_t candidate_count =
        candidates != NULL ? collect_candidates(lobby, characters, candidates,
                                                characters->count)
                           : 0U;

    free(candidates);

    const mano_button_style_t add_style = {
        false,
        false,
        candidate_count == 0U,
        MANO_THEME_SMALL_SIZE,
        MANO_TEXT_ALIGN_CENTER,
        opacity,
        1.0F,
    };

    if (ready &&
        mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-add", sizeof("role-add") - 1U),
            (mano_rect_t){mano_rect_right(content) - add_width, header_top,
                          add_width, MANO_ROLE_HEADER_HEIGHT},
            add_label, add_size, &add_style)) {
        state->role_add_choice = (mano_dropdown_state_t){
            .open = false,
            .has_selected = true,
            .selected = 0U,
        };
        state->role_add_open = true;
        mano_fade_sync(&state->role_add_modal, true);
    }
}

void mano_lobby_host_draw_role_modal(const mano_lobby_host_t *host,
                                     const mano_frame_t *frame,
                                     const mano_new_game_state_t *state) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    mano_screen_advance_fade(frame, &state->role_list_modal);

    if (lobby == NULL || !lobby->role_list_open) {
        mano_fade_reset(&state->role_list_modal);
        return;
    }

    const float opacity = mano_fade_alpha(&state->role_list_modal);

    if (opacity <= 0.0F) {
        if (state->role_list_modal.target <= 0.0F) {
            release_role_list_modal(game, state);
        }

        return;
    }

    const float rows_height =
        lobby->prepared_roles.count == 0U
            ? MANO_ROLE_EMPTY_HEIGHT
            : (float)lobby->prepared_roles.count * MANO_ROLE_ROW_PITCH;

    const float height = MANO_FORM_DIALOG_CONTENT_TOP +
                         MANO_ROLE_HEADER_HEIGHT + MANO_ROLE_FIRST_GAP +
                         rows_height + MANO_ROLE_FOOTER_GAP +
                         MANO_THEME_MODAL_FOOTER_HEIGHT +
                         MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "roomHostRoles", 13);

    const bool ready =
        !state->role_add_open && mano_fade_revealed(&state->role_list_modal);

    const mano_dialog_shape_t shape = {
        .width = MANO_ROLE_MODAL_WIDTH,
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
    const mano_rect_t footer = mano_dialog_window_footer_box(shell);
    const bool ready_now = mano_dialog_window_ready(shell);

    const mano_store_t *data = mano_game_data(game);
    const mano_character_list_t *characters =
        data != NULL ? mano_store_characters(data) : NULL;

    draw_role_list_header(frame, lobby, state, characters, content, alpha,
                          ready_now);

    const float rows_top =
        content.y + MANO_ROLE_HEADER_HEIGHT + MANO_ROLE_FIRST_GAP;

    const mano_rect_t list_view = {
        .x = content.x,
        .y = rows_top,
        .w = content.w,
        .h = fmaxf(0.0F, footer.y - MANO_ROLE_FOOTER_GAP - rows_top),
    };

    const mano_widget_id_t scroll_id = mano_widget_key("role-list-scroll", 16);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, list_view, rows_height);

    size_t remove_index = SIZE_MAX;

    if (lobby->prepared_roles.count == 0U) {
        const char *empty =
            mano_locale_tr(mano_locale_instance(), "roleListEmpty", 13);

        mano_screen_label(frame,
                          (mano_rect_t){.x = list_view.x,
                                        .y = rows_top - offset,
                                        .w = list_view.w,
                                        .h = MANO_ROLE_EMPTY_HEIGHT},
                          empty, strlen(empty), MANO_THEME_SMALL_SIZE,
                          mano_color_scaled_alpha(mano_theme_secondary, alpha),
                          MANO_TEXT_ALIGN_LEFT);
    } else {
        for (size_t index = 0U; index < lobby->prepared_roles.count; ++index) {
            draw_role_row(
                frame, lobby, index,
                (mano_rect_t){.x = list_view.x,
                              .y = rows_top - offset +
                                   ((float)index * MANO_ROLE_ROW_PITCH),
                              .w = list_view.w,
                              .h = MANO_ROW_HEIGHT},
                alpha, &remove_index);
        }
    }

    if (remove_index != SIZE_MAX) {
        free(lobby->prepared_roles.items[remove_index].character_id);

        for (size_t index = remove_index;
             index + 1U < lobby->prepared_roles.count; ++index) {
            lobby->prepared_roles.items[index] =
                lobby->prepared_roles.items[index + 1U];
        }

        --lobby->prepared_roles.count;
    }

    const mano_scroll_view_t view = {.content_height = rows_height,
                                     .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                list_view, view, alpha);

    const char *ok = mano_locale_tr(mano_locale_instance(), "commonOk", 8);
    const char *cancel =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_dialog_labels_t labels = {
        .confirm = ok,
        .confirm_size = strlen(ok),
        .cancel = cancel,
        .cancel_size = strlen(cancel),
    };

    const mano_dialog_look_t look = {
        .confirm_primary = true,
        .confirm_enabled = true,
        .opacity = alpha,
    };

    mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer, labels, look,
        mano_widget_key("role-confirm", sizeof("role-confirm") - 1U),
        mano_widget_key("role-cancel", sizeof("role-cancel") - 1U));

    if (ready_now && mano_screen_consume_escape(frame)) {
        action = MANO_DIALOG_ACTION_CANCEL;
    }

    mano_dialog_window_destroy(shell);

    if (action == MANO_DIALOG_ACTION_CONFIRM) {
        mano_lobby_host_confirm_role_modal(host);
    } else if (action == MANO_DIALOG_ACTION_CANCEL) {
        mano_lobby_host_cancel_role_modal(host);
    }
}

void mano_new_game_roles_draw_role_add_modal(const mano_frame_t *frame,
                                             const mano_game_t *game,
                                             mano_new_game_state_t *state) {
    mano_screen_advance_fade(frame, &state->role_add_modal);

    if (!state->role_add_open && !mano_fade_visible(&state->role_add_modal)) {
        release_role_add_modal(state);
        return;
    }

    const float opacity = mano_fade_alpha(&state->role_add_modal);

    if (opacity <= 0.0F) {
        if (!state->role_add_open && state->role_add_modal.target <= 0.0F) {
            release_role_add_modal(state);
        }

        return;
    }

    const float height = MANO_FORM_DIALOG_CONTENT_TOP + MANO_FORM_ROW_GAP +
                         MANO_ROW_HEIGHT + MANO_ROLE_FOOTER_GAP +
                         MANO_THEME_MODAL_FOOTER_HEIGHT +
                         MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "roleListAddTitle", 16);

    const bool ready =
        state->role_add_open && mano_fade_revealed(&state->role_add_modal);

    const mano_dialog_shape_t shape = {
        .width = MANO_ROLE_ADD_DIALOG_WIDTH,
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
    const mano_rect_t footer = mano_dialog_window_footer_box(shell);
    const bool ready_now = mano_dialog_window_ready(shell);

    const mano_store_t *data = mano_game_data(game);
    const mano_character_list_t *characters =
        data != NULL ? mano_store_characters(data) : NULL;
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    const size_t character_count = characters != NULL ? characters->count : 0U;

    size_t *candidates = character_count > 0U
                             ? malloc(character_count * sizeof(*candidates))
                             : NULL;

    const size_t candidate_count =
        candidates != NULL && lobby != NULL
            ? collect_candidates(lobby, characters, candidates, character_count)
            : 0U;

    const size_t option_count = candidate_count + 1U;
    const char **options = calloc(option_count, sizeof(*options));

    const char *pick =
        mano_locale_tr(mano_locale_instance(), "roleListPick", 12);

    if (options != NULL) {
        options[0] = pick != NULL ? pick : "";

        for (size_t index = 0U; index < candidate_count; ++index) {
            const char *name = characters->items[candidates[index]].name;
            options[index + 1U] = name != NULL ? name : "";
        }

        mano_dropdown_state_sync(
            &state->role_add_choice, state->role_add_choice.open,
            (int)state->role_add_choice.selected, option_count);

        const char *label =
            mano_locale_tr(mano_locale_instance(), "roleListCharacter", 17);

        const mano_form_field_row_t field = {
            .area = content,
            .top = content.y + MANO_FORM_ROW_GAP,
            .share = {.value = 0.40F},
            .label = label,
            .label_size = strlen(label),
            .opacity = alpha,
            .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
        };

        const mano_row_boxes_t row = mano_form_field_row_begin(frame, &field);

        mano_panel_block_t *covered = mano_panel_block_create(frame);

        const mano_dropdown_field_spec_t spec = {
            .id = mano_widget_key("role-add-choice",
                                  sizeof("role-add-choice") - 1U),
            .value_box = row.control,
            .options = options,
            .count = option_count,
            .state = &state->role_add_choice,
            .covered = covered,
            .look = {.enabled = ready_now, .opacity = alpha},
        };

        mano_dropdown_field_draw(frame, &spec);
        mano_panel_block_destroy(covered);
    } else {
        mano_dropdown_state_sync(&state->role_add_choice, false, 0, 0U);
    }

    const char *add = mano_locale_tr(mano_locale_instance(), "commonAdd", 9);
    const char *cancel =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const size_t selected = state->role_add_choice.selected;
    const bool confirm_enabled = ready_now && selected > 0U;

    const mano_dialog_labels_t labels = {
        .confirm = add,
        .confirm_size = strlen(add),
        .cancel = cancel,
        .cancel_size = strlen(cancel),
    };

    const mano_dialog_look_t look = {
        .confirm_primary = true,
        .confirm_enabled = confirm_enabled,
        .opacity = alpha,
    };

    mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer, labels, look,
        mano_widget_key("role-add-confirm", sizeof("role-add-confirm") - 1U),
        mano_widget_key("role-add-cancel", sizeof("role-add-cancel") - 1U));

    if (ready_now && mano_screen_consume_escape(frame)) {
        action = MANO_DIALOG_ACTION_CANCEL;
    }

    mano_dialog_window_destroy(shell);

    if (action == MANO_DIALOG_ACTION_CONFIRM && confirm_enabled &&
        selected <= candidate_count && candidates != NULL && lobby != NULL &&
        characters != NULL) {
        const size_t picked = candidates[selected - 1U];
        const mano_character_t *choice = &characters->items[picked];
        const size_t index = lobby->prepared_roles.count;

        if (mano_lobby_host_role_list_copy(&lobby->prepared_roles,
                                           lobby->prepared_roles.items,
                                           lobby->prepared_roles.count + 1U)) {
            const size_t length = choice->id != NULL ? strlen(choice->id) : 0U;

            lobby->prepared_roles.items[index].character_id =
                mano_ui_text_duplicate(choice->id, length);

            if (lobby->prepared_roles.items[index].character_id != NULL) {
                lobby->prepared_roles.items[index].unique = false;
            }

            mano_new_game_roles_close_role_add_modal(state);
        }
    } else if (action == MANO_DIALOG_ACTION_CANCEL) {
        mano_new_game_roles_close_role_add_modal(state);
    }

    free(options);
    free(candidates);
}
