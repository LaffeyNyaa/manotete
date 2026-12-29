#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_items_admin.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_ITEMS_EDITOR_WIDTH 560.0F
#define MANO_PLAY_ITEMS_EDITOR_HEIGHT 620.0F
#define MANO_PLAY_ITEMS_EDITOR_LABEL_SHARE 0.22F
#define MANO_PLAY_ITEMS_EDITOR_DESCRIPTION_HEIGHT 132.0F
#define MANO_PLAY_ITEMS_EDITOR_LABEL_GAP 8.0F
#define MANO_PLAY_ITEMS_EDITOR_NOTE_GAP 12.0F
#define MANO_PLAY_ITEMS_EDITOR_ROW_GAP MANO_FORM_ROW_GAP
#define MANO_PLAY_ITEMS_EDITOR_CONTROL_GAP 8.0F

typedef struct mano_play_editor_notes {
    float error;
    float pending;
} mano_play_editor_notes_t;

static const char *play_items_editor_scene_label(const mano_play_room_t *room,
                                                 int32_t index, size_t *size) {
    if (index < 0 || (size_t)index >= room->map.scenes.count) {
        *size = 0U;
        return "";
    }

    const char *name = room->map.scenes.items[index].name;

    if (name == NULL) {
        *size = 0U;
        return "";
    }

    *size = strlen(name);
    return name;
}

static bool
play_items_location_names_option(const mano_item_location_t *option,
                                 const mano_item_location_t *stored) {
    if (option->kind != stored->kind) {
        return false;
    }

    switch (option->kind) {
    case MANO_ITEM_LOCATION_SCENE:
        return option->scene == stored->scene;
    case MANO_ITEM_LOCATION_UNIQUE_ROLE:
        return option->character_id != NULL && stored->character_id != NULL &&
               option->character_name != NULL &&
               stored->character_name != NULL &&
               strcmp(option->character_id, stored->character_id) == 0 &&
               strcmp(option->character_name, stored->character_name) == 0;
    case MANO_ITEM_LOCATION_PLAYER:
        return option->nickname != NULL && stored->nickname != NULL &&
               option->character_name != NULL &&
               stored->character_name != NULL &&
               strcmp(option->nickname, stored->nickname) == 0 &&
               strcmp(option->character_name, stored->character_name) == 0;
    }

    return false;
}

static void play_items_location_values_clear(mano_items_admin_state_t *state) {
    for (size_t index = 0U; index < state->location_count; ++index) {
        mano_item_location_destroy(&state->location_values[index]);
    }

    free(state->location_values);
    state->location_values = NULL;
    state->location_count = 0U;
    state->location_capacity = 0U;
}

static bool play_items_location_values_push(mano_items_admin_state_t *state,
                                            const mano_item_location_t *value) {
    if (state->location_count == state->location_capacity) {
        const size_t capacity =
            state->location_capacity == 0U ? 8U : state->location_capacity * 2U;

        mano_item_location_t *items =
            realloc(state->location_values, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        state->location_values = items;
        state->location_capacity = capacity;
    }

    state->location_values[state->location_count] = *value;
    ++state->location_count;
    return true;
}

void mano_play_items_admin_snapshot_image_sequence(
    mano_items_admin_state_t *state, mano_game_t *game) {
    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);

    const mano_play_room_driver_t *driver =
        mano_play_driver_as_room_driver(active);

    if (driver != NULL) {
        state->image_sequence =
            mano_play_room_driver_item_image_result(driver).sequence;
    }
}

void mano_play_items_admin_build_location_options(
    mano_items_admin_state_t *state, mano_game_t *game,
    const mano_item_definition_t *existing) {
    mano_text_list_clear(&state->location_labels);
    play_items_location_values_clear(state);

    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room != NULL) {
        for (size_t index = 0U; index < room->map.scenes.count; ++index) {
            mano_item_location_t where = {0};

            if (mano_item_location_at_scene(&where, (int32_t)index) !=
                MANO_OK) {
                continue;
            }

            const char *scene_name = room->map.scenes.items[index].name;

            const mano_text_result_t label = mano_item_location_text(
                &where, scene_name != NULL ? scene_name : "",
                scene_name != NULL ? strlen(scene_name) : 0U);

            if (label.text != NULL) {
                (void)mano_text_list_push(&state->location_labels, label.text,
                                          strlen(label.text));

                free(label.text);
            }

            (void)play_items_location_values_push(state, &where);
        }
    }

    mano_playable_role_list_t roles = mano_playable_roles(game);

    for (size_t index = 0U; index < roles.count; ++index) {
        const mano_playable_role_t *role = &roles.items[index];

        if (!role->unique) {
            continue;
        }

        mano_item_location_t where = {0};

        const mano_item_role_key_t key = {
            .character_id = role->id,
            .character_id_size = strlen(role->id),
            .name = role->name,
            .name_size = strlen(role->name),
        };

        if (mano_item_location_at_role(&where, &key) != MANO_OK) {
            continue;
        }

        const mano_text_result_t label = mano_locale_format(
            mano_locale_instance(), "itemsAdminUniqueOption", role->name);

        if (label.text != NULL) {
            (void)mano_text_list_push(&state->location_labels, label.text,
                                      strlen(label.text));

            free(label.text);
        }

        (void)play_items_location_values_push(state, &where);
    }

    mano_playable_role_list_destroy(&roles);

    if (room != NULL) {
        for (size_t index = 0U; index < room->players.count; ++index) {
            const mano_play_player_t *player = &room->players.items[index];

            if (!mano_play_listed_player(player) ||
                player->info.observer != 0U) {
                continue;
            }

            size_t nickname_size = 0U;
            size_t character_size = 0U;

            const char *nickname =
                mano_wire_text(player->info.nickname,
                               sizeof(player->info.nickname), &nickname_size);

            const char *character = mano_wire_text(
                player->info.character_name,
                sizeof(player->info.character_name), &character_size);

            mano_item_location_t where = {0};

            const mano_item_player_key_t key = {
                .uuid = "",
                .uuid_size = 0U,
                .nickname = nickname,
                .nickname_size = nickname_size,
                .character_name = character,
                .character_name_size = character_size,
            };

            if (mano_item_location_at_player(&where, &key) != MANO_OK) {
                continue;
            }

            const mano_text_result_t label =
                mano_item_location_text(&where, "", 0U);

            if (label.text != NULL) {
                (void)mano_text_list_push(&state->location_labels, label.text,
                                          strlen(label.text));

                free(label.text);
            }

            (void)play_items_location_values_push(state, &where);
        }
    }

    state->location_open = false;
    state->has_location_selected = false;
    state->location_selected = 0U;

    if (existing != NULL) {
        for (size_t index = 0U; index < state->location_count; ++index) {
            if (play_items_location_names_option(&state->location_values[index],
                                                 &existing->where)) {
                state->has_location_selected = true;
                state->location_selected = index;
                break;
            }
        }

        if (!state->has_location_selected) {
            size_t scene_size = 0U;

            const char *scene =
                room != NULL ? play_items_editor_scene_label(
                                   room, existing->where.scene, &scene_size)
                             : "";

            const mano_text_result_t where_text =
                mano_item_location_text(&existing->where, scene, scene_size);

            const mano_text_result_t label = mano_locale_format(
                mano_locale_instance(), "itemsAdminOffline",
                where_text.text != NULL ? where_text.text : "");

            if (label.text != NULL) {
                (void)mano_text_list_push(&state->location_labels, label.text,
                                          strlen(label.text));

                free(label.text);
            }

            free(where_text.text);
            (void)play_items_location_values_push(state, &existing->where);
            state->has_location_selected = true;
            state->location_selected = state->location_count - 1U;
        }
    } else if (state->location_count > 0U) {
        state->has_location_selected = true;
        state->location_selected = 0U;
    }
}

void mano_play_items_admin_draw_image_row(mano_game_t *game,
                                          mano_frame_t *frame,
                                          mano_items_admin_state_t *state,
                                          const mano_play_room_driver_t *driver,
                                          mano_row_boxes_t row, bool ready,
                                          float opacity) {
    (void)game;
    const char *label = mano_play_tr("itemsAdminImage");

    mano_screen_field_label(frame, row.label, label, strlen(label), opacity,
                            0.0F);

    const char *browse_label = mano_play_tr("itemsAdminBrowse");
    const size_t browse_size = strlen(browse_label);

    const float browse_width =
        mano_screen_button_width(frame, browse_label, browse_size,
                                 (mano_button_metrics_t){
                                     .size = MANO_THEME_SMALL_SIZE,
                                     .padding = 12.0F,
                                     .height = MANO_ROW_HEIGHT,
                                 });

    const mano_rect_t browse = {
        mano_rect_right(row.control) - browse_width,
        row.control.y,
        browse_width,
        MANO_ROW_HEIGHT,
    };

    const mano_rect_t name_box = {
        row.control.x,
        row.control.y,
        fmaxf(1.0F,
              browse.x - MANO_PLAY_ITEMS_EDITOR_CONTROL_GAP - row.control.x),
        MANO_ROW_HEIGHT,
    };

    const char *image_name = mano_play_text_cstr(&state->image_name);
    const bool empty = state->image_name.size == 0U;
    const char *shown = empty ? mano_play_tr("itemsAdminNoImage") : image_name;

    mano_play_label_elided(
        frame, name_box, shown, strlen(shown), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(
            empty ? mano_theme_secondary : mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT);

    const mano_button_style_t browse_style = {
        .alpha = opacity,
        .disabled = !ready,
        .font_size = MANO_THEME_SMALL_SIZE,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-items-browse",
                            sizeof("play-items-browse") - 1U),
            browse, browse_label, browse_size, &browse_style) &&
        ready) {
        (void)mano_play_text_clear(&state->editor_error);

        state->image_sequence =
            mano_play_room_driver_item_image_result(driver).sequence;

        const char *filter_key = "filterImages";
        const char *pattern = "jpg;jpeg;png;webp";

        mano_dialog_host_open_dialog(
            mano_game_dialogs(game), MANO_DIALOG_KIND_ITEM_IMAGE, filter_key,
            strlen(filter_key), pattern, strlen(pattern));
    }
}

void mano_play_items_admin_poll_image_result(
    mano_items_admin_state_t *state, const mano_play_room_driver_t *driver) {
    const mano_item_image_upload_t upload =
        mano_play_room_driver_item_image_result(driver);

    if (upload.sequence == 0U || upload.sequence <= state->image_sequence) {
        return;
    }

    state->image_sequence = upload.sequence;

    if (!upload.ok) {
        (void)mano_play_text_set(&state->editor_error,
                                 mano_play_tr("itemErrorInvalidImage"),
                                 strlen(mano_play_tr("itemErrorInvalidImage")));

        return;
    }

    state->draft.has_image = true;
    state->draft.image_hash = upload.hash;
    state->draft.image_size = upload.size;
    size_t name_size = 0U;

    const char *name =
        upload.rel != NULL
            ? mano_play_items_admin_image_file_name(upload.rel, &name_size)
            : "";

    (void)mano_play_text_set(&state->image_name, name, name_size);
}

void mano_play_items_admin_poll_save_result(
    mano_items_admin_state_t *state, const mano_play_room_driver_t *driver) {
    if (!state->submitted) {
        return;
    }

    const mano_item_admin_result_t result =
        mano_play_room_driver_item_result(driver);

    if (result.sequence == 0U || result.sequence <= state->result_sequence) {
        return;
    }

    state->result_sequence = result.sequence;

    if (result.action == MANO_ITEM_ADMIN_ACTION) {
        return;
    }

    state->submitted = false;

    if (result.ok) {
        const char *ok_text = mano_play_tr("itemResultOk");
        (void)mano_play_text_set(&state->feedback, ok_text, strlen(ok_text));

        state->feedback_seen =
            mano_play_room_driver_item_feedback_generation(driver);

        state->editor_open = false;
        return;
    }

    const char *error_text = result.reason_key != NULL
                                 ? mano_play_tr(result.reason_key)
                                 : mano_play_tr("itemErrorInvalidName");

    (void)mano_play_text_set(&state->editor_error, error_text,
                             strlen(error_text));
}

static const char *
play_items_pending_label(const mano_items_admin_state_t *state,
                         bool uploading) {
    if (state->submitted) {
        return mano_play_tr("itemsAdminSaving");
    }

    if (uploading) {
        return mano_play_tr("itemsAdminUploading");
    }

    return "";
}

static float play_items_message_height(mano_frame_t *frame, const char *text,
                                       size_t size,
                                       const mano_text_style_t *style,
                                       float width) {
    if (size == 0U) {
        return 0.0F;
    }

    return mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), text, size,
        style, width);
}

static float play_items_editor_content_height(mano_play_editor_notes_t notes) {
    float height = MANO_ROW_HEIGHT + MANO_PLAY_ITEMS_EDITOR_ROW_GAP +
                   MANO_ROW_HEIGHT + MANO_PLAY_ITEMS_EDITOR_ROW_GAP + 20.0F +
                   MANO_PLAY_ITEMS_EDITOR_LABEL_GAP +
                   MANO_PLAY_ITEMS_EDITOR_DESCRIPTION_HEIGHT +
                   MANO_PLAY_ITEMS_EDITOR_ROW_GAP + MANO_ROW_HEIGHT;

    if (notes.error > 0.0F) {
        height += MANO_PLAY_ITEMS_EDITOR_NOTE_GAP + notes.error;
    }

    if (notes.pending > 0.0F) {
        height += MANO_PLAY_ITEMS_EDITOR_NOTE_GAP + notes.pending;
    }

    return height;
}

bool mano_play_items_admin_build_definition(mano_items_admin_state_t *state) {
    size_t offset = 0U;
    size_t length = 0U;
    const char *name = mano_play_text_cstr(&state->name);
    mano_utf8_trim_ascii(name, state->name.size, &offset, &length);

    if (length == 0U) {
        const char *error = mano_play_tr("itemsAdminNameRequired");
        (void)mano_play_text_set(&state->editor_error, error, strlen(error));
        return false;
    }

    if (state->name.size > MANO_ITEM_NAME_CAPACITY - 1U) {
        const char *error = mano_play_tr("itemsAdminNameTooLong");
        (void)mano_play_text_set(&state->editor_error, error, strlen(error));
        return false;
    }

    if (state->description.size > MANO_ITEM_DESCRIPTION_CAPACITY - 1U) {
        const char *error = mano_play_tr("itemsAdminDescriptionTooLong");
        (void)mano_play_text_set(&state->editor_error, error, strlen(error));
        return false;
    }

    if (!state->has_location_selected ||
        state->location_selected >= state->location_count) {
        const char *error = mano_play_tr("itemsAdminLocationRequired");
        (void)mano_play_text_set(&state->editor_error, error, strlen(error));
        return false;
    }

    mano_item_definition_destroy(&state->draft);
    state->draft.name = malloc(length + 1U);

    if (state->draft.name == NULL) {
        return false;
    }

    memcpy(state->draft.name, name + offset, length);
    state->draft.name[length] = '\0';
    const char *description = mano_play_text_cstr(&state->description);
    state->draft.description = malloc(state->description.size + 1U);

    if (state->draft.description == NULL) {
        return false;
    }

    memcpy(state->draft.description, description, state->description.size);
    state->draft.description[state->description.size] = '\0';
    mano_item_location_destroy(&state->draft.where);
    state->draft.where = state->location_values[state->location_selected];

    memset(&state->location_values[state->location_selected], 0,
           sizeof(state->location_values[state->location_selected]));

    return true;
}

void mano_play_items_admin_reset_editor(mano_items_admin_state_t *state) {
    state->editing = false;
    mano_item_definition_destroy(&state->draft);
    memset(&state->draft, 0, sizeof(state->draft));
    (void)mano_play_text_clear(&state->name);
    (void)mano_play_text_clear(&state->description);
    (void)mano_play_text_clear(&state->image_name);
    state->image_sequence = 0U;
    (void)mano_play_text_clear(&state->editor_error);
    state->submitted = false;
    state->result_sequence = 0U;
    mano_text_list_clear(&state->location_labels);
    play_items_location_values_clear(state);
    state->location_open = false;
    state->has_location_selected = false;
    state->location_selected = 0U;
}

void mano_play_items_admin_open_add(mano_items_admin_state_t *state,
                                    mano_game_t *game) {
    mano_play_items_admin_reset_editor(state);
    mano_play_items_admin_snapshot_image_sequence(state, game);
    mano_play_items_admin_build_location_options(state, game, NULL);
    state->editor_open = true;
}

void mano_play_items_admin_open_edit(mano_items_admin_state_t *state,
                                     mano_game_t *game,
                                     const mano_item_definition_t *entry) {
    mano_play_items_admin_reset_editor(state);
    state->editing = true;
    state->draft.id = entry->id;
    state->draft.has_image = entry->has_image;
    state->draft.image_hash = entry->image_hash;
    state->draft.image_size = entry->image_size;

    (void)mano_play_text_set(&state->name, entry->name,
                             entry->name != NULL ? strlen(entry->name) : 0U);

    (void)mano_play_text_set(
        &state->description, entry->description,
        entry->description != NULL ? strlen(entry->description) : 0U);

    if (entry->has_image) {
        const mano_text_result_t rel = mano_item_image_rel(entry->image_hash);

        if (rel.text != NULL) {
            size_t name_size = 0U;

            const char *file =
                mano_play_items_admin_image_file_name(rel.text, &name_size);

            (void)mano_play_text_set(&state->image_name, file, name_size);
            free(rel.text);
        }
    }

    mano_play_items_admin_build_location_options(state, game, entry);
    mano_play_items_admin_snapshot_image_sequence(state, game);
    state->editor_open = true;
}

static void play_items_editor_noop_pick(int index, void *user) {
    (void)index;
    (void)user;
}

void mano_play_view_draw_items_editor(mano_play_view_t *view, mano_game_t *game,
                                      mano_frame_t *frame, bool open) {
    mano_play_view_state_t *play_state = mano_play_view_state(view);
    mano_items_admin_state_t *editor = &play_state->items_admin;
    const float opacity = mano_fade_alpha(&editor->editor);

    if (opacity <= 0.0F) {
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);
    mano_play_room_driver_t *driver = mano_play_driver_as_room_driver(active);

    if (driver == NULL) {
        return;
    }

    const bool covered = mano_fade_visible(&editor->remove);
    const bool ready = open && mano_fade_revealed(&editor->editor) && !covered;
    mano_play_items_admin_poll_image_result(editor, driver);
    mano_play_items_admin_poll_save_result(editor, driver);
    const bool uploading = mano_play_room_driver_item_image_pending(driver);

    const char *title = mano_play_tr(editor->editing ? "itemsAdminEditTitle"
                                                     : "itemsAdminAddTitle");

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame,
                                  (mano_dialog_shape_t){
                                      .width = MANO_PLAY_ITEMS_EDITOR_WIDTH,
                                      .height = MANO_PLAY_ITEMS_EDITOR_HEIGHT,
                                      .margin = MANO_PLAY_MODAL_MARGIN,
                                  },
                                  title, strlen(title), opacity,
                                  open && mano_fade_revealed(&editor->editor));

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);
    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const mano_rect_t body = {
        area.x,
        area.y,
        area.w,
        fmaxf(0.0F, footer.y - MANO_PLAY_ITEMS_EDITOR_NOTE_GAP - area.y),
    };

    const mano_text_style_t note_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const char *error_text = mano_play_text_cstr(&editor->editor_error);
    const char *pending_text = play_items_pending_label(editor, uploading);

    const mano_play_editor_notes_t notes = {
        .error = play_items_message_height(
            frame, error_text, editor->editor_error.size, &note_style, body.w),
        .pending = play_items_message_height(
            frame, pending_text, strlen(pending_text), &note_style, body.w),
    };

    const float content_height = play_items_editor_content_height(notes);

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-items-editor-scroll", sizeof("play-items-editor-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, body, content_height);

    const float row_width = mano_scroll_content_width(body, content_height);

    float y = body.y - offset;

    const mano_rect_t image_row = {
        body.x,
        y,
        row_width,
        MANO_ROW_HEIGHT,
    };

    mano_play_items_admin_draw_image_row(
        game, frame, editor, driver,
        mano_form_split_row(
            image_row, y,
            (mano_row_share_t){MANO_PLAY_ITEMS_EDITOR_LABEL_SHARE}),
        ready, opacity);

    y += MANO_ROW_HEIGHT + MANO_PLAY_ITEMS_EDITOR_ROW_GAP;

    const mano_row_boxes_t name_row = mano_form_split_row(
        (mano_rect_t){body.x, y, row_width, MANO_ROW_HEIGHT}, y,
        (mano_row_share_t){MANO_PLAY_ITEMS_EDITOR_LABEL_SHARE});

    const char *name_label = mano_play_tr("itemsAdminName");

    mano_screen_field_label(frame, name_row.label, name_label,
                            strlen(name_label), opacity, 0.0F);

    (void)mano_text_field_widget_text_input(
        mano_frame_text_fields(frame),
        mano_widget_key("play-items-name", sizeof("play-items-name") - 1U),
        name_row.control, &editor->name, MANO_ITEM_NAME_CAPACITY - 1U, false,
        opacity, MANO_TEXT_CHARSET_ANY);

    y += MANO_ROW_HEIGHT + MANO_PLAY_ITEMS_EDITOR_ROW_GAP;

    const char *description_label = mano_play_tr("itemsAdminDescription");

    mano_screen_field_label(frame, (mano_rect_t){body.x, y, row_width, 20.0F},
                            description_label, strlen(description_label),
                            opacity, 0.0F);

    y += 20.0F + MANO_PLAY_ITEMS_EDITOR_LABEL_GAP;

    (void)mano_text_area_widget_text_area(
        mano_frame_text_areas(frame),
        mano_widget_key("play-items-description",
                        sizeof("play-items-description") - 1U),
        (mano_rect_t){body.x, y, row_width,
                      MANO_PLAY_ITEMS_EDITOR_DESCRIPTION_HEIGHT},
        &editor->description, MANO_ITEM_DESCRIPTION_CAPACITY - 1U, ready,
        opacity);

    y += MANO_PLAY_ITEMS_EDITOR_DESCRIPTION_HEIGHT +
         MANO_PLAY_ITEMS_EDITOR_ROW_GAP;

    const mano_row_boxes_t location_row = mano_form_split_row(
        (mano_rect_t){body.x, y, row_width, MANO_ROW_HEIGHT}, y,
        (mano_row_share_t){MANO_PLAY_ITEMS_EDITOR_LABEL_SHARE});

    const char *location_label = mano_play_tr("itemsAdminLocation");

    mano_screen_field_label(frame, location_row.label, location_label,
                            strlen(location_label), opacity, 0.0F);

    if (editor->location_labels.count > 0U) {
        mano_dropdown_state_t pick = {
            .open = editor->location_open,
            .has_selected = editor->has_location_selected,
            .selected = editor->location_selected,
        };

        mano_form_dropdown_field(
            frame,
            mano_widget_key("play-items-location",
                            sizeof("play-items-location") - 1U),
            location_row.control,
            (const char *const *)editor->location_labels.items,
            editor->location_labels.count, &pick, play_items_editor_noop_pick,
            NULL, ready && !editor->submitted, opacity);

        editor->location_open = pick.open;
        editor->has_location_selected = pick.has_selected;
        editor->location_selected = pick.selected;
    } else {
        const char *required = mano_play_tr("itemsAdminLocationRequired");

        mano_play_label_elided(
            frame, location_row.control, required, strlen(required),
            MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_LEFT);
    }

    y += MANO_ROW_HEIGHT;

    if (notes.error > 0.0F) {
        y += MANO_PLAY_ITEMS_EDITOR_NOTE_GAP;

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), error_text,
            editor->editor_error.size,
            (mano_rect_t){body.x, y, row_width, notes.error}, &note_style);

        y += notes.error;
    }

    if (notes.pending > 0.0F) {
        y += MANO_PLAY_ITEMS_EDITOR_NOTE_GAP;

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), pending_text,
            strlen(pending_text),
            (mano_rect_t){body.x, y, row_width, notes.pending}, &note_style);
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);

    const bool saveable = !editor->submitted && !uploading;
    const char *confirm = mano_play_tr("commonSave");
    const char *cancel = mano_play_tr("commonCancel");

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer,
        (mano_dialog_labels_t){
            .confirm = confirm,
            .confirm_size = strlen(confirm),
            .cancel = cancel,
            .cancel_size = strlen(cancel),
        },
        (mano_dialog_look_t){
            .confirm_primary = true,
            .confirm_enabled = saveable,
            .opacity = opacity,
        },
        mano_widget_key("play-items-save", sizeof("play-items-save") - 1U),
        mano_widget_key("play-items-cancel", sizeof("play-items-cancel") - 1U));

    if (mano_form_dialog_cancelled(frame,
                                   action == MANO_DIALOG_ACTION_CANCEL)) {
        editor->editor_open = false;
        (void)mano_play_text_clear(&editor->editor_error);
        mano_dialog_window_destroy(shell);
        return;
    }

    if (action == MANO_DIALOG_ACTION_CONFIRM && ready && saveable &&
        mano_play_items_admin_build_definition(editor)) {
        (void)mano_play_text_clear(&editor->editor_error);
        editor->submitted = true;

        editor->result_sequence =
            mano_play_room_driver_item_feedback_generation(driver);

        if (editor->editing) {
            mano_play_room_driver_submit_item_update(driver, &editor->draft);
        } else {
            mano_play_room_driver_submit_item_create(driver, &editor->draft);
        }
    }

    mano_dialog_window_destroy(shell);
}

void mano_play_items_admin_state_release(mano_items_admin_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_play_items_admin_reset_editor(state);
    mano_play_text_release(&state->remove_name);
    mano_play_text_release(&state->feedback);
    mano_text_list_destroy(&state->location_labels);
    free(state->location_values);
    state->location_values = NULL;
    state->location_count = 0U;
    state->location_capacity = 0U;
}
