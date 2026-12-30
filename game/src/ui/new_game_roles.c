#include "manotete/game/ui/new_game_roles.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_join.h"

#define MANO_ROLE_MODAL_WIDTH 420.0F
#define MANO_ROLE_ROW_PITCH 40.0F
#define MANO_ROLE_EMPTY_HEIGHT 36.0F
#define MANO_ROLE_HEADER_HEIGHT 32.0F
#define MANO_ROLE_FIRST_GAP 12.0F
#define MANO_ROLE_FOOTER_GAP 10.0F
#define MANO_ROLE_DIALOG_TOP 56.0F
#define MANO_ROLE_DIALOG_PADDING 16.0F

static void release_role_add_modal(mano_new_game_state_t *state) {
    state->role_add_open = false;
    state->role_add_index = 0;
    state->role_add_dropdown_open = false;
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
    state->role_add_dropdown_open = false;
    mano_fade_sync(&state->role_add_modal, false);
}

static void draw_modal_frame(mano_frame_t *frame, mano_rect_t box,
                             float opacity) {
    const mano_panel_look_t look = {
        .face = mano_theme_dialog,
        .line = mano_theme_border_strong,
        .radius = MANO_THEME_PANEL_RADIUS,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), box, look,
                                       opacity);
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

void mano_lobby_host_draw_role_modal(const mano_lobby_host_t *host,
                                     mano_frame_t *frame,
                                     mano_new_game_state_t *state) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    (void)mano_game_data(game);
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

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const float rows_height =
        lobby->prepared_roles.count == 0U
            ? MANO_ROLE_EMPTY_HEIGHT
            : (float)lobby->prepared_roles.count * MANO_ROLE_ROW_PITCH;

    const float height = MANO_ROLE_DIALOG_TOP + MANO_ROLE_FIRST_GAP +
                         MANO_ROLE_HEADER_HEIGHT + rows_height +
                         MANO_ROLE_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT +
                         MANO_ROLE_DIALOG_PADDING + MANO_THEME_STROKE;

    const mano_rect_t box = {
        .x = (viewport.w - MANO_ROLE_MODAL_WIDTH) * 0.5F,
        .y = (viewport.h - height) * 0.5F,
        .w = MANO_ROLE_MODAL_WIDTH,
        .h = height,
    };

    draw_modal_frame(frame, box, opacity);

    const char *header =
        mano_locale_tr(mano_locale_instance(), "roomHostRoles", 13);

    mano_screen_label(
        frame,
        (mano_rect_t){.x = box.x + MANO_ROLE_DIALOG_PADDING,
                      .y = box.y + MANO_ROLE_FIRST_GAP,
                      .w = box.w - (MANO_ROLE_DIALOG_PADDING * 2.0F),
                      .h = MANO_ROLE_HEADER_HEIGHT},
        header, strlen(header), MANO_THEME_SECTION_SIZE, mano_theme_body_text,
        MANO_TEXT_ALIGN_LEFT);

    const float rows_top = box.y + MANO_ROLE_DIALOG_TOP + MANO_ROLE_FIRST_GAP;

    const float footer_top = mano_rect_bottom(box) -
                             MANO_THEME_MODAL_FOOTER_HEIGHT -
                             MANO_ROLE_DIALOG_PADDING;

    const mano_rect_t list_view = {
        .x = box.x + MANO_ROLE_DIALOG_PADDING,
        .y = rows_top,
        .w = box.w - (MANO_ROLE_DIALOG_PADDING * 2.0F),
        .h = fmaxf(0.0F, footer_top - MANO_ROLE_FOOTER_GAP - rows_top),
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
                          mano_theme_secondary, MANO_TEXT_ALIGN_LEFT);
    } else {
        for (size_t index = 0U; index < lobby->prepared_roles.count; ++index) {
            draw_role_row(
                frame, lobby, index,
                (mano_rect_t){.x = list_view.x,
                              .y = rows_top - offset +
                                   ((float)index * MANO_ROLE_ROW_PITCH),
                              .w = list_view.w,
                              .h = MANO_ROW_HEIGHT},
                opacity, &remove_index);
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
                                list_view, view, opacity);

    const float footer_y = footer_top;
    const char *add = mano_locale_tr(mano_locale_instance(), "commonAdd", 9);
    const char *ok = mano_locale_tr(mano_locale_instance(), "commonOk", 8);

    const char *cancel =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_button_style_t button_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("role-add", 8),
            (mano_rect_t){.x = box.x + MANO_ROLE_DIALOG_PADDING,
                          .y = footer_y,
                          .w = 100.0F,
                          .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
            add, strlen(add), &button_style)) {
        state->role_add_open = true;
        mano_fade_sync(&state->role_add_modal, true);
    }

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-confirm", sizeof("role-confirm") - 1U),
            (mano_rect_t){.x = mano_rect_right(box) - 220.0F,
                          .y = footer_y,
                          .w = 100.0F,
                          .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
            ok, strlen(ok), &button_style)) {
        mano_lobby_host_confirm_role_modal(host);
    }

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-cancel", sizeof("role-cancel") - 1U),
            (mano_rect_t){.x = mano_rect_right(box) - 110.0F,
                          .y = footer_y,
                          .w = 100.0F,
                          .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
            cancel, strlen(cancel), &button_style)) {
        mano_lobby_host_cancel_role_modal(host);
    }
}

void mano_new_game_roles_draw_role_add_modal(mano_frame_t *frame,
                                             mano_game_t *game,
                                             mano_new_game_state_t *state) {
    (void)mano_game_data(game);
    mano_screen_advance_fade(frame, &state->role_add_modal);

    if (!state->role_add_open) {
        mano_fade_reset(&state->role_add_modal);
        return;
    }

    const float opacity = mano_fade_alpha(&state->role_add_modal);

    if (opacity <= 0.0F) {
        if (state->role_add_modal.target <= 0.0F) {
            release_role_add_modal(state);
        }

        return;
    }

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const float width = 340.0F;
    const float height = 180.0F;

    const mano_rect_t box = {
        .x = (viewport.w - width) * 0.5F,
        .y = (viewport.h - height) * 0.5F,
        .w = width,
        .h = height,
    };

    draw_modal_frame(frame, box, opacity);

    const char *label =
        mano_locale_tr(mano_locale_instance(), "roomHostRoles", 13);

    const char *cancel =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_button_style_t button_style = {.alpha = opacity};

    mano_screen_label(
        frame,
        (mano_rect_t){.x = box.x + MANO_ROLE_DIALOG_PADDING,
                      .y = box.y + MANO_ROLE_DIALOG_PADDING,
                      .w = box.w - (MANO_ROLE_DIALOG_PADDING * 2.0F),
                      .h = 28.0F},
        label, strlen(label), MANO_THEME_SECTION_SIZE, mano_theme_body_text,
        MANO_TEXT_ALIGN_LEFT);

    const char *add = mano_locale_tr(mano_locale_instance(), "commonAdd", 9);

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-add-confirm",
                            sizeof("role-add-confirm") - 1U),
            (mano_rect_t){.x = box.x + MANO_ROLE_DIALOG_PADDING,
                          .y = mano_rect_bottom(box) -
                               MANO_THEME_MODAL_FOOTER_HEIGHT - 8.0F,
                          .w = 100.0F,
                          .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
            add, strlen(add), &button_style)) {
        const mano_store_t *data = mano_game_data(game);

        if (data != NULL) {
            const mano_character_list_t *characters =
                mano_store_characters(data);

            const size_t index = (size_t)state->role_add_index;

            if (index < characters->count) {
                mano_lobby_state_t *lobby =
                    mano_lobby_form_state(mano_game_lobby(game));

                const char *id = characters->items[index].id;
                const size_t id_size = strlen(id);
                char *copy = malloc(id_size + 1U);

                if (copy != NULL) {
                    memcpy(copy, id, id_size);
                    copy[id_size] = '\0';

                    if (lobby->prepared_roles.count ==
                        lobby->prepared_roles.capacity) {
                        const size_t capacity =
                            lobby->prepared_roles.capacity == 0U
                                ? 4U
                                : lobby->prepared_roles.capacity * 2U;

                        mano_lobby_host_role_t *grown =
                            realloc(lobby->prepared_roles.items,
                                    capacity * sizeof(*grown));

                        if (grown != NULL) {
                            lobby->prepared_roles.items = grown;
                            lobby->prepared_roles.capacity = capacity;
                        }
                    }

                    if (lobby->prepared_roles.count <
                        lobby->prepared_roles.capacity) {
                        lobby->prepared_roles
                            .items[lobby->prepared_roles.count++] =

                            (mano_lobby_host_role_t){.character_id = copy,
                                                     .unique = false};
                    } else {
                        free(copy);
                    }
                }
            }
        }

        release_role_add_modal(state);
    }

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("role-add-cancel", sizeof("role-add-cancel") - 1U),
            (mano_rect_t){.x = mano_rect_right(box) - MANO_ROLE_DIALOG_PADDING -
                               100.0F,
                          .y = mano_rect_bottom(box) -
                               MANO_THEME_MODAL_FOOTER_HEIGHT - 8.0F,
                          .w = 100.0F,
                          .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
            cancel, strlen(cancel), &button_style)) {
        release_role_add_modal(state);
    }
}
