#include "manotete/game/ui/play_items_admin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_ITEMS_WINDOW_WIDTH 880.0F
#define MANO_PLAY_ITEMS_WINDOW_HEIGHT 560.0F
#define MANO_PLAY_ITEMS_ROW_HEIGHT 72.0F
#define MANO_PLAY_ITEMS_ROW_GAP 8.0F
#define MANO_PLAY_ITEMS_ROW_PADDING 12.0F
#define MANO_PLAY_ITEMS_THUMB_SIZE 56.0F
#define MANO_PLAY_ITEMS_COLUMN_GAP 12.0F
#define MANO_PLAY_ITEMS_HEADER_GAP 12.0F
#define MANO_PLAY_ITEMS_FOOTER_GAP 16.0F
#define MANO_PLAY_ITEMS_ACTION_HEIGHT 32.0F
#define MANO_PLAY_ITEMS_CROSS_SIZE 32.0F
#define MANO_PLAY_ITEMS_ACTION_FONT 16
#define MANO_PLAY_ITEMS_LOCATION_FONT 16
#define MANO_PLAY_ITEMS_LOCATION_SHARE 0.40F

typedef struct mano_play_items_row_boxes {
    mano_rect_t thumb;
    mano_rect_t name;
    mano_rect_t location;
    mano_rect_t edit;
    mano_rect_t cross;
} mano_play_items_row_boxes_t;

static const char *play_items_scene_label(const mano_play_room_t *room,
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

static char *play_items_location_label(const mano_item_location_t *where,
                                       const mano_play_room_t *room) {
    size_t scene_size = 0U;
    const char *scene = play_items_scene_label(room, where->scene, &scene_size);

    const mano_text_result_t result =
        mano_item_location_text(where, scene, scene_size);

    return result.text;
}

mano_texture_id_t
mano_play_items_admin_item_texture(const mano_game_t *game,
                                   const mano_play_driver_t *driver,
                                   const mano_item_definition_t *entry) {
    if (!entry->has_image) {
        return MANO_TEXTURE_NONE;
    }

    const mano_text_result_t path =
        mano_play_driver_item_image_path(driver, entry->image_hash.bytes);

    if (path.text == NULL || path.text[0] == '\0') {
        free(path.text);
        return MANO_TEXTURE_NONE;
    }

    mano_asset_cache_t *cache = mano_game_assets(game);

    const mano_texture_id_t texture =
        cache != NULL
            ? mano_asset_cache_texture(cache, path.text, strlen(path.text))
            : MANO_TEXTURE_NONE;

    free(path.text);
    return texture;
}

const char *mano_play_items_admin_image_file_name(const char *rel,
                                                  size_t *size) {
    const char *slash = strrchr(rel, '/');
    const char *backslash = strrchr(rel, '\\');
    const char *last = slash > backslash ? slash : backslash;
    const char *start = last != NULL ? last + 1 : rel;
    *size = strlen(start);
    return start;
}

static mano_play_items_row_boxes_t
play_items_row_layout(mano_rect_t row, float location_width, float edit_width) {
    const float left = row.x + MANO_PLAY_ITEMS_ROW_PADDING;

    const mano_rect_t thumb = {
        left,
        row.y + ((row.h - MANO_PLAY_ITEMS_THUMB_SIZE) * 0.5F),
        MANO_PLAY_ITEMS_THUMB_SIZE,
        MANO_PLAY_ITEMS_THUMB_SIZE,
    };

    const float action_y =
        row.y + ((row.h - MANO_PLAY_ITEMS_ACTION_HEIGHT) * 0.5F);

    const mano_rect_t cross = {
        mano_rect_right(row) - MANO_PLAY_ITEMS_ROW_PADDING -
            MANO_PLAY_ITEMS_CROSS_SIZE,
        row.y + ((row.h - MANO_PLAY_ITEMS_CROSS_SIZE) * 0.5F),
        MANO_PLAY_ITEMS_CROSS_SIZE,
        MANO_PLAY_ITEMS_CROSS_SIZE,
    };

    const mano_rect_t edit = {
        cross.x - MANO_PLAY_ITEMS_COLUMN_GAP - edit_width,
        action_y,
        edit_width,
        MANO_PLAY_ITEMS_ACTION_HEIGHT,
    };

    const float text_left =
        mano_rect_right(thumb) + (MANO_PLAY_ITEMS_COLUMN_GAP * 2.0F);

    const float text_right = edit.x - MANO_PLAY_ITEMS_COLUMN_GAP;

    const mano_rect_t location = {
        text_right - location_width,
        row.y,
        location_width,
        row.h,
    };

    const mano_rect_t name = {
        text_left,
        row.y,
        fmaxf(1.0F, location.x - MANO_PLAY_ITEMS_COLUMN_GAP - text_left),
        row.h,
    };

    return (mano_play_items_row_boxes_t){
        .thumb = thumb,
        .name = name,
        .location = location,
        .edit = edit,
        .cross = cross,
    };
}

bool mano_play_items_admin_draw_items_header(
    const mano_frame_t *frame, const mano_items_admin_state_t *state,
    mano_rect_t header, bool ready, mano_play_items_header_paint_t paint) {
    const char *add_label = mano_play_tr("commonAdd");
    const size_t add_size = strlen(add_label);

    const mano_rect_t add_box = {
        mano_rect_right(header) - paint.add_width,
        header.y,
        paint.add_width,
        header.h,
    };

    const mano_button_style_t add_style = {
        .alpha = paint.opacity,
        .disabled = !ready,
    };

    const bool add_pressed = mano_button_widget_button(
        mano_frame_buttons(frame),
        mano_widget_key("play-items-add", sizeof("play-items-add") - 1U),
        add_box, add_label, add_size, &add_style);

    const mano_rect_t feedback_box = {
        header.x,
        header.y,
        fmaxf(1.0F, add_box.x - MANO_PLAY_ITEMS_COLUMN_GAP - header.x),
        header.h,
    };

    const char *feedback = mano_play_text_cstr(&state->feedback);

    mano_play_label_elided(
        frame, feedback_box, feedback, strlen(feedback), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, paint.opacity),
        MANO_TEXT_ALIGN_LEFT);

    return ready && add_pressed;
}

mano_play_items_row_action_t mano_play_items_admin_draw_items_row(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_play_driver_t *driver, const mano_play_room_t *room,
    const mano_item_definition_t *entry, size_t index, mano_rect_t box,
    bool ready, mano_play_items_row_paint_t paint) {
    const float location_width =
        fmaxf(1.0F, box.w * MANO_PLAY_ITEMS_LOCATION_SHARE);

    const mano_play_items_row_boxes_t boxes =
        play_items_row_layout(box, location_width, paint.edit_width);

    const mano_widget_id_t row_id = mano_widget_key_index(
        "play-items-row", sizeof("play-items-row") - 1U, index);

    mano_play_row_face(frame, row_id, box, false, false, paint.opacity);

    const mano_card_geometry_t thumb_card =
        mano_card_geometry_flush(boxes.thumb, MANO_THEME_CONTROL_RADIUS);

    const mano_card_face_look_t thumb_look = {
        .tint = mano_theme_control,
        .has_border = true,
        .border = mano_theme_border,
        .image = mano_play_items_admin_item_texture(game, driver, entry),
        .image_aspect = 0.0F,
        .fit = MANO_CARD_FIT_CONTAIN,
        .image_dim = 1.0F,
        .opacity = paint.opacity,
    };

    mano_card_surface_draw_face(frame, &thumb_card, &thumb_look);

    const char *name = entry->name != NULL ? entry->name : "";

    mano_text_style_t name_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, paint.opacity),
        MANO_TEXT_ALIGN_LEFT, boxes.name.h, MANO_FONT_FACE_BODY);

    name_style.ellipsis = true;

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          name, strlen(name), boxes.name, &name_style);

    char *location = play_items_location_label(&entry->where, room);

    mano_text_style_t location_style = mano_make_text_style(
        MANO_PLAY_ITEMS_LOCATION_FONT,
        mano_color_scaled_alpha(mano_theme_secondary, paint.opacity),
        MANO_TEXT_ALIGN_LEFT, boxes.location.h, MANO_FONT_FACE_BODY);

    location_style.ellipsis = true;

    if (location != NULL) {
        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), location,
            strlen(location), boxes.location, &location_style);

        free(location);
    }

    const char *edit_label = mano_play_tr("commonEdit");

    const mano_button_style_t edit_style = {
        .alpha = paint.opacity,
        .disabled = !ready,
        .font_size = MANO_PLAY_ITEMS_ACTION_FONT,
    };

    const bool edit_pressed = mano_button_widget_button(
        mano_frame_buttons(frame),
        mano_widget_key_index("play-items-edit", sizeof("play-items-edit") - 1U,
                              index),
        boxes.edit, edit_label, strlen(edit_label), &edit_style);

    const mano_widget_id_t cross_id = mano_widget_key_index(
        "play-items-remove", sizeof("play-items-remove") - 1U, index);

    const mano_card_geometry_t cross_card =
        mano_card_geometry_flush(boxes.cross, MANO_THEME_CONTROL_RADIUS);

    const mano_rect_t cross_slot = mano_card_cross_slot(cross_card);
    const bool over_cross = ready && mano_frame_hot(frame, cross_slot);

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);

    if (over_cross && buttons.pressed &&
        mano_focus_state_pressed_id(focus) == 0) {
        mano_focus_state_set_pressed_id(focus, cross_id);
    }

    bool remove_pressed = false;

    if (buttons.released && mano_focus_state_pressed_id(focus) == cross_id) {
        mano_focus_state_set_pressed_id(focus, 0);
        remove_pressed = over_cross;
    }

    mano_card_surface_draw_cross(frame, cross_id,
                                 mano_frame_state(frame, cross_id), &cross_card,
                                 ready, paint.opacity);

    if (remove_pressed) {
        return MANO_PLAY_ITEMS_ROW_REMOVE;
    }

    return ready && edit_pressed ? MANO_PLAY_ITEMS_ROW_EDIT
                                 : MANO_PLAY_ITEMS_ROW_NONE;
}

void mano_play_items_admin_open_remove(mano_items_admin_state_t *state,
                                       const mano_item_definition_t *entry) {
    state->remove_id = entry->id;
    const char *name = entry->name != NULL ? entry->name : "";
    (void)mano_play_text_set(&state->remove_name, name, strlen(name));
    state->remove_open = true;
}

void mano_play_view_draw_items_window(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame, bool open) {
    mano_play_view_state_t *play_state = mano_play_view_state(view);
    mano_items_admin_state_t *items = &play_state->items_admin;
    const float opacity = mano_fade_alpha(&items->items);

    if (opacity <= 0.0F) {
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);
    mano_play_room_driver_t *driver = mano_play_driver_as_room_driver(active);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (driver == NULL || room == NULL) {
        return;
    }

    const bool covered =
        mano_fade_visible(&items->editor) || mano_fade_visible(&items->remove);

    const bool ready = open && mano_fade_revealed(&items->items) && !covered;
    const char *title = mano_play_tr("itemsAdminTitle");

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame,
                                  (mano_dialog_shape_t){
                                      .width = MANO_PLAY_ITEMS_WINDOW_WIDTH,
                                      .height = MANO_PLAY_ITEMS_WINDOW_HEIGHT,
                                      .margin = MANO_PLAY_MODAL_MARGIN,
                                  },
                                  title, strlen(title), opacity,
                                  open && mano_fade_revealed(&items->items));

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);
    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const uint64_t generation =
        mano_play_room_driver_item_feedback_generation(driver);

    const mano_item_admin_result_t result =
        mano_play_room_driver_item_result(driver);

    if (generation != 0U && generation != items->feedback_seen &&
        result.action != MANO_ITEM_ADMIN_ACTION) {
        items->feedback_seen = generation;

        const mano_text_result_t feedback =
            mano_play_room_driver_item_feedback_text(driver);

        if (feedback.text != NULL) {
            (void)mano_play_text_set(&items->feedback, feedback.text,
                                     strlen(feedback.text));

            free(feedback.text);
        }
    }

    const mano_rect_t header = {
        area.x,
        area.y,
        area.w,
        MANO_ROW_HEIGHT,
    };

    const char *add_label = mano_play_tr("commonAdd");

    const float add_width =
        mano_screen_button_width(frame, add_label, strlen(add_label),
                                 (mano_button_metrics_t){
                                     .size = MANO_THEME_BODY_SIZE,
                                     .padding = 12.0F,
                                     .height = MANO_ROW_HEIGHT,
                                 });

    if (mano_play_items_admin_draw_items_header(
            frame, items, header, ready,
            (mano_play_items_header_paint_t){
                .opacity = opacity,
                .add_width = add_width,
            })) {
        mano_play_items_admin_open_add(items, game);
    }

    const float body_top =
        mano_rect_bottom(header) + MANO_PLAY_ITEMS_HEADER_GAP;

    const mano_rect_t body = {
        area.x,
        body_top,
        area.w,
        fmaxf(0.0F, footer.y - MANO_PLAY_ITEMS_FOOTER_GAP - body_top),
    };

    const mano_item_definition_list_t *entries =
        mano_play_room_driver_items(driver);

    const size_t count = entries != NULL ? entries->count : 0U;
    const float stride = MANO_PLAY_ITEMS_ROW_HEIGHT + MANO_PLAY_ITEMS_ROW_GAP;
    const float content_height = stride * (float)count;
    const float row_width = mano_scroll_content_width(body, content_height);

    const mano_widget_id_t scroll_id =
        mano_widget_key("play-items-scroll", sizeof("play-items-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, body, content_height);

    const char *edit_label = mano_play_tr("commonEdit");

    const float edit_width =
        mano_screen_button_width(frame, edit_label, strlen(edit_label),
                                 (mano_button_metrics_t){
                                     .size = MANO_PLAY_ITEMS_ACTION_FONT,
                                     .padding = 12.0F,
                                     .height = MANO_PLAY_ITEMS_ACTION_HEIGHT,
                                 });

    float y = body.y - offset;

    for (size_t index = 0U; index < count; ++index) {
        const mano_rect_t row = {
            body.x,
            y,
            row_width,
            MANO_PLAY_ITEMS_ROW_HEIGHT,
        };

        const mano_play_items_row_action_t action =
            mano_play_items_admin_draw_items_row(game, frame, active, room,
                                                 &entries->items[index], index,
                                                 row, ready,
                                                 (mano_play_items_row_paint_t){
                                                     .edit_width = edit_width,
                                                     .opacity = opacity,
                                                 });

        if (action == MANO_PLAY_ITEMS_ROW_EDIT) {
            mano_play_items_admin_open_edit(items, game,
                                            &entries->items[index]);
        } else if (action == MANO_PLAY_ITEMS_ROW_REMOVE) {
            mano_play_items_admin_open_remove(items, &entries->items[index]);
        }

        y += stride;
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);

    if (count == 0U) {
        const char *empty = mano_play_tr("itemsAdminEmpty");

        mano_play_label(frame, body, empty, strlen(empty),
                        MANO_THEME_SMALL_SIZE,
                        mano_color_scaled_alpha(mano_theme_secondary, opacity),
                        MANO_TEXT_ALIGN_CENTER);
    }

    const char *close_label = mano_play_tr("commonClose");

    const mano_rect_t close_box =
        mano_screen_button_box(frame, (mano_point_t){footer.x, footer.y},
                               close_label, strlen(close_label),
                               (mano_button_metrics_t){
                                   .size = MANO_THEME_BODY_SIZE,
                                   .padding = 12.0F,
                                   .height = MANO_THEME_MODAL_FOOTER_HEIGHT,
                               });

    const mano_button_style_t close_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-items-close",
                            sizeof("play-items-close") - 1U),
            close_box, close_label, strlen(close_label), &close_style) &&
        ready) {
        items->items_open = false;
    }

    if (ready && !items->editor_open && !items->remove_open &&
        mano_screen_consume_escape(frame)) {
        items->items_open = false;
    }

    mano_dialog_window_destroy(shell);
}

void mano_play_view_draw_items_remove(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame, bool open) {
    (void)game;
    mano_items_admin_state_t *items = &mano_play_view_state(view)->items_admin;
    const float opacity = mano_fade_alpha(&items->remove);

    if (opacity <= 0.0F) {
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);
    mano_play_room_driver_t *driver = mano_play_driver_as_room_driver(active);

    if (driver == NULL) {
        return;
    }

    const bool ready = open && mano_fade_revealed(&items->remove);
    const char *title = mano_play_tr("itemsAdminDeleteTitle");

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame,
                                  (mano_dialog_shape_t){
                                      .width = 480.0F,
                                      .height = 208.0F,
                                      .margin = MANO_PLAY_MODAL_MARGIN,
                                  },
                                  title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);

    mano_text_style_t question_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    question_style.wrap = true;

    const char *remove_name = mano_play_text_cstr(&items->remove_name);

    const mano_text_result_t question = mano_locale_format(
        mano_locale_instance(), "itemsAdminDeleteConfirm", remove_name);

    if (question.text != NULL) {
        const float question_height = mano_text_engine_measure_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            question.text, strlen(question.text), &question_style, area.w);

        const mano_rect_t question_box = {
            area.x,
            area.y,
            area.w,
            question_height,
        };

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            question.text, strlen(question.text), question_box,
            &question_style);

        free(question.text);
    }

    const mano_rect_t footer = {
        area.x,
        mano_rect_bottom(area) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        area.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const char *confirm = mano_play_tr("commonDelete");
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
            .confirm_primary = false,
            .confirm_danger = true,
            .confirm_enabled = items->remove_id != 0U,
            .opacity = opacity,
        },
        mano_widget_key("play-items-delete-confirm",
                        sizeof("play-items-delete-confirm") - 1U),
        mano_widget_key("play-items-delete-cancel",
                        sizeof("play-items-delete-cancel") - 1U));

    const bool cancelled =
        mano_form_dialog_cancelled(frame, action == MANO_DIALOG_ACTION_CANCEL);

    if (cancelled) {
        items->remove_open = false;
    } else if (action == MANO_DIALOG_ACTION_CONFIRM && ready &&
               items->remove_id != 0U) {
        mano_play_room_driver_submit_item_delete(driver, items->remove_id);
        items->remove_open = false;
    }

    mano_dialog_window_destroy(shell);
}
