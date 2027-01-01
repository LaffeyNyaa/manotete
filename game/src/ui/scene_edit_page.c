#include "manotete/game/ui/scene_edit_page.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

#define SCENE_PI 3.14159265358979323846F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_label_list_destroy(mano_label_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

static void init_buffer(mano_text_buffer_t *buffer) {
    buffer->data = NULL;
    buffer->size = 0U;
    buffer->capacity = 0U;
    (void)mano_ui_text_set(buffer, "", 0U);
}

void mano_scene_state_init(mano_scene_state_t *view) {
    memset(view, 0, sizeof(*view));
    view->synced_scene = SIZE_MAX;
    view->preview_fade = (mano_fade_t){.speed = 5.0F};
    view->adjacent_modal = (mano_fade_t){.speed = 8.0F};
    init_buffer(&view->name);
    init_buffer(&view->x);
    init_buffer(&view->y);
    init_buffer(&view->z);
    init_buffer(&view->yaw);
}

void mano_scene_state_destroy(mano_scene_state_t *view) {
    if (view == NULL) {
        return;
    }

    free(view->name.data);
    free(view->x.data);
    free(view->y.data);
    free(view->z.data);
    free(view->yaw.data);
    free(view->adjacent.slots);
    mano_label_list_destroy(&view->music_labels);
    memset(view, 0, sizeof(*view));
}

static bool parse_finite_float(const char *text, float *out) {
    if (text == NULL || *text == '\0') {
        return false;
    }

    char *end = NULL;
    const float value = strtof(text, &end);

    if (end == text || !isfinite(value)) {
        return false;
    }

    while (*end != '\0') {
        if (!isspace((unsigned char)*end)) {
            return false;
        }

        ++end;
    }

    *out = value;
    return true;
}

static void set_fixed(mano_text_buffer_t *buffer, double value, size_t digits) {
    char text[64];

    const int written =
        snprintf(text, sizeof(text), "%.*f", (int)digits, value);

    if (written > 0) {
        (void)mano_ui_text_set(buffer, text, (size_t)written);
    }
}

bool mano_label_list_push(mano_label_list_t *list, const char *text,
                          size_t size) {
    if (list->count == list->capacity) {
        const size_t capacity = list->capacity == 0U ? 8U : list->capacity * 2U;
        char **items = realloc(list->items, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = capacity;
    }

    char *copy = mano_ui_text_duplicate(text, size);

    if (copy == NULL) {
        return false;
    }

    list->items[list->count++] = copy;
    return true;
}

static size_t music_selected(const mano_map_t *map_data,
                             const mano_scene_t *item) {
    size_t index = 0U;

    if (mano_map_music_index(
            map_data, item->music_id != NULL ? item->music_id : "",
            item->music_id != NULL ? strlen(item->music_id) : 0U, &index)) {
        return index + 1U;
    }

    return 0U;
}

static const char *music_label(const mano_map_t *map_data,
                               const mano_scene_t *item) {
    size_t index = 0U;

    if (item->music_id != NULL &&
        mano_map_music_index(map_data, item->music_id, strlen(item->music_id),
                             &index)) {
        const mano_music_track_t *track =
            mano_map_music_const_at(map_data, index);

        if (track != NULL && track->name != NULL) {
            return track->name;
        }
    }

    return TR("musicGlobal");
}

void mano_scene_edit_page_sync_fields(const mano_scene_state_t *view,
                                      const mano_scene_t *item) {
    const char *name = item->name != NULL ? item->name : "";
    (void)mano_ui_text_set(&view->name, name, strlen(name));
    set_fixed(&view->x, (double)item->position[0], 2U);
    set_fixed(&view->y, (double)item->position[1], 2U);
    set_fixed(&view->z, (double)item->position[2], 2U);
    set_fixed(&view->yaw, (double)(item->yaw * 180.0F / SCENE_PI), 1U);
}

void mano_scene_edit_page_apply_position(const mano_game_t *game,
                                         const mano_map_t *map_data,
                                         mano_scene_t *item, size_t axis,
                                         const char *text, size_t text_size) {
    char buffer[64];

    const size_t size =
        text_size < sizeof(buffer) - 1U ? text_size : sizeof(buffer) - 1U;

    memcpy(buffer, text, size);
    buffer[size] = '\0';

    float value = 0.0F;

    if (axis >= 3U || !parse_finite_float(buffer, &value) ||
        !(fabsf(value - item->position[axis]) > 0.0001F)) {
        return;
    }

    item->position[axis] = value;
    (void)mano_store_map_save(mano_game_data(game), map_data);
    mano_game_map_editor(game)->has_floor_y = false;
}

void mano_scene_edit_page_apply_yaw(const mano_game_t *game,
                                    const mano_map_t *map_data,
                                    mano_scene_t *item, const char *text,
                                    size_t text_size) {
    char buffer[64];

    const size_t size =
        text_size < sizeof(buffer) - 1U ? text_size : sizeof(buffer) - 1U;

    memcpy(buffer, text, size);
    buffer[size] = '\0';

    float degrees = 0.0F;

    if (!parse_finite_float(buffer, &degrees) ||
        !(fabsf(degrees - (item->yaw * 180.0F / SCENE_PI)) > 0.0001F)) {
        return;
    }

    item->yaw = degrees * SCENE_PI / 180.0F;
    (void)mano_store_map_save(mano_game_data(game), map_data);
}

const mano_label_list_t *
mano_scene_edit_page_cached_music_labels(mano_scene_state_t *view,
                                         const mano_map_t *map_data) {
    uint64_t key = 2166136261U;
    const char *language = mano_locale_language(mano_locale_instance());
    const char *map_id = map_data->id != NULL ? map_data->id : "";

    for (const char *cursor = language != NULL ? language : ""; *cursor != '\0';
         ++cursor) {
        key = (key ^ (uint64_t)(unsigned char)*cursor) * 16777619U;
    }

    for (const char *cursor = map_id; *cursor != '\0'; ++cursor) {
        key = (key ^ (uint64_t)(unsigned char)*cursor) * 16777619U;
    }

    for (size_t index = 0U; index < map_data->musics.count; ++index) {
        const mano_music_track_t *track = &map_data->musics.items[index];

        for (const char *cursor = track->id != NULL ? track->id : "";
             *cursor != '\0'; ++cursor) {
            key = (key ^ (uint64_t)(unsigned char)*cursor) * 16777619U;
        }

        for (const char *cursor = track->name != NULL ? track->name : "";
             *cursor != '\0'; ++cursor) {
            key = (key ^ (uint64_t)(unsigned char)*cursor) * 16777619U;
        }
    }

    if (view->music_labels.count != 0U && view->music_labels_key == key) {
        return &view->music_labels;
    }

    mano_label_list_destroy(&view->music_labels);
    const char *global = TR("musicGlobal");
    (void)mano_label_list_push(&view->music_labels, global, strlen(global));

    for (size_t index = 0U; index < map_data->musics.count; ++index) {
        const char *name = map_data->musics.items[index].name;

        (void)mano_label_list_push(&view->music_labels,
                                   name != NULL ? name : "",
                                   name != NULL ? strlen(name) : 0U);
    }

    view->music_labels_key = key;
    return &view->music_labels;
}

void mano_scene_edit_page_draw_preview(const mano_game_t *game,
                                       const mano_frame_t *frame,
                                       const mano_scene_state_t *view,
                                       mano_rect_t box,
                                       const mano_scene_t *item) {
    const mano_corners_t radius =
        mano_uniform_corners(MANO_SCENE_EDIT_PREVIEW_RADIUS);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    mano_draw_list_t *draw = mano_surface_painter_draw(painter);

    mano_draw_list_fill_rounded(draw, box, mano_theme_surface, radius);

    mano_draw_list_stroke(draw, box, mano_theme_border, radius,
                          MANO_THEME_STROKE);

    const mano_rect_t inner = mano_rect_inset_uniform(box, MANO_THEME_STROKE);

    if (!view->preview_ready) {
        const char *loading = TR("loadingTitle");

        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_BODY_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_CENTER,
            inner.h, MANO_FONT_FACE_BODY);

        mano_text_engine_draw(mano_surface_painter_text(painter), draw, loading,
                              strlen(loading), inner, &style);

        return;
    }

    const mano_texture_id_t texture =
        item->image != NULL ? mano_game_resolve_texture(game, item->image)
                            : MANO_TEXTURE_NONE;

    if (texture == MANO_TEXTURE_NONE) {
        return;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size(mano_game_gpu(game), texture);

    if (size.width <= 0 || size.height <= 0) {
        return;
    }

    const float aspect = (float)size.width / (float)size.height;

    const mano_rect_t fit_area =
        mano_rect_inset_uniform(inner, MANO_THEME_STROKE);

    if (fit_area.w <= 0.0F || fit_area.h <= 0.0F) {
        return;
    }

    const float scale =
        fminf(fit_area.w / (float)size.width, fit_area.h / (float)size.height);

    const float image_w = fmaxf(1.0F, roundf((float)size.width * scale));
    const float image_h = fmaxf(1.0F, roundf((float)size.height * scale));

    const mano_rect_t target = {
        .x = inner.x + roundf((inner.w - image_w) * 0.5F),
        .y = inner.y + roundf((inner.h - image_h) * 0.5F),
        .w = image_w,
        .h = image_h,
    };

    const mano_image_style_t image_style = {
        .tint = mano_color_scaled_alpha(
            mano_color_rgb(0xFFFFFFU, 255U),
            mano_modal_alpha(view->preview_fade.current)),
        .radius = mano_uniform_corners(0.0F),
        .cover = false,
    };

    mano_draw_list_image(draw, texture, target, image_style, aspect);
}

static const char *on_music_shown(int selected, void *user) {
    (void)selected;

    struct {
        mano_game_t *game;
        mano_map_t *map_data;
        mano_scene_t *item;
    } *ctx = user;

    return music_label(ctx->map_data, ctx->item);
}

static void on_music_pick(int index, void *user) {
    struct {
        mano_game_t *game;
        mano_map_t *map_data;
        mano_scene_t *item;
    } *ctx = user;

    const char *track_id = NULL;

    if (index > 0 && (size_t)index <= ctx->map_data->musics.count) {
        const mano_music_track_t *track =
            mano_map_music_const_at(ctx->map_data, (size_t)index - 1U);

        track_id = track != NULL ? track->id : NULL;
    }

    const char *current =
        ctx->item->music_id != NULL ? ctx->item->music_id : "";

    const char *next = track_id != NULL ? track_id : "";

    if (strcmp(current, next) != 0) {
        char *copy = mano_ui_text_duplicate(next, strlen(next));

        if (copy != NULL) {
            free(ctx->item->music_id);
            ctx->item->music_id = copy;
            (void)mano_store_map_save(mano_game_data(ctx->game), ctx->map_data);
        }
    }
}

void mano_scene_edit_page_draw_music_row(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         const mano_scene_state_t *view,
                                         const mano_map_t *map_data,
                                         mano_scene_t *item, mano_rect_t area,
                                         float top,
                                         mano_panel_block_t *covered) {
    const char *label = TR("sceneMusic");

    const mano_row_boxes_t row = mano_form_field_row_begin(
        frame, &(mano_form_field_row_t){
                   .area = area,
                   .top = top,
                   .share = {.value = 0.35F},
                   .label = label,
                   .label_size = strlen(label),
                   .opacity = 1.0F,
                   .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
               });

    const mano_label_list_t *labels =
        mano_scene_edit_page_cached_music_labels(view, map_data);

    const char **options = NULL;

    if (labels->count > 0U) {
        options = calloc(labels->count, sizeof(*options));

        if (options == NULL) {
            return;
        }

        for (size_t index = 0U; index < labels->count; ++index) {
            options[index] = labels->items[index];
        }
    }

    const size_t selected = music_selected(map_data, item);

    mano_dropdown_state_sync(&view->music_dropdown, view->music_dropdown.open,
                             (int)selected, labels->count);

    struct {
        mano_game_t *game;
        mano_map_t *map_data;
        mano_scene_t *item;
    } ctx = {game, map_data, item};

    const mano_dropdown_field_spec_t spec = {
        .id = mano_widget_key("dd-music", 8),
        .value_box = row.control,
        .options = options,
        .count = labels->count,
        .state = &view->music_dropdown,
        .on_pick = on_music_pick,
        .pick_user = &ctx,
        .covered = covered,
        .look = {.shown = on_music_shown,
                 .shown_user = &ctx,
                 .enabled = true,
                 .opacity = 1.0F},
    };

    mano_dropdown_field_draw(frame, &spec);
    free(options);
}

void mano_scene_edit_page_draw_echo_row(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_map_t *map_data,
                                        mano_scene_t *item, mano_rect_t area,
                                        float top) {
    const char *label = TR("sceneIndoorEcho");

    const mano_form_check_row_t row = {
        .area = area,
        .top = top,
        .share = {.value = 0.35F},
        .id = mano_widget_key("scene-indoor-echo", 17),
        .label = label,
        .label_size = strlen(label),
        .value = item->indoor_echo,
        .enabled = true,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    if (!mano_form_check_row(frame, &row)) {
        return;
    }

    item->indoor_echo = !item->indoor_echo;
    (void)mano_store_map_save(mano_game_data(game), map_data);

    const mano_map_scene_ref_t ref = {
        .map = mano_game_map_editor(game)->map_index,
        .scene = mano_game_map_editor(game)->scene_index,
    };

    (void)mano_store_map_scene_echo_changed(mano_game_data(game), ref,
                                            item->indoor_echo);
}

void mano_scene_edit_page_draw_name_row(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_scene_state_t *view,
                                        mano_scene_t *item,
                                        const mano_map_t *map_data,
                                        mano_rect_t area, float top) {
    const char *label = TR("sceneName");

    const mano_row_boxes_t row = mano_form_field_row_begin(
        frame, &(mano_form_field_row_t){
                   .area = area,
                   .top = top,
                   .share = {.value = 0.35F},
                   .label = label,
                   .label_size = strlen(label),
                   .opacity = 1.0F,
                   .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
               });

    const mano_text_input_result_t result = mano_screen_text_field(
        frame, mano_widget_key("scene-name", 10), row.control, &view->name,
        MANO_NAME_CAPACITY - 1U, 1.0F, MANO_TEXT_CHARSET_ANY);

    if (!result.changed) {
        return;
    }

    const char *text = view->name.data != NULL ? view->name.data : "";
    char clamped[MANO_NAME_CAPACITY];
    const size_t size = mano_text_length(text, sizeof(clamped) - 1U);
    memcpy(clamped, text, size);
    clamped[size] = '\0';

    if (item->name == NULL || strcmp(item->name, clamped) != 0) {
        char *copy = mano_ui_text_duplicate(clamped, size);

        if (copy != NULL) {
            free(item->name);
            item->name = copy;
            (void)mano_store_map_save(mano_game_data(game), map_data);
        }
    }
}

void mano_scene_edit_page_draw_image_section(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_scene_state_t *view, const mano_scene_t *item, mano_rect_t area,
    const mano_scene_edit_panel_boxes_t *layout, float origin,
    const mano_scene_edit_form_rows_t *rows, float content_w) {
    const char *image = TR("sceneImage");

    mano_form_section_title(frame, area, origin + rows->image_section, image,
                            strlen(image));

    const float preview_w = fminf(MANO_SCENE_EDIT_PREVIEW_WIDTH, content_w);

    const float preview_h = preview_w * (MANO_SCENE_EDIT_PREVIEW_HEIGHT /
                                         MANO_SCENE_EDIT_PREVIEW_WIDTH);

    const mano_rect_t preview_box = {
        .x = layout->content_x,
        .y = origin + rows->preview,
        .w = preview_w + (MANO_THEME_STROKE * 2.0F),
        .h = preview_h + (MANO_THEME_STROKE * 2.0F),
    };

    mano_scene_edit_page_draw_preview(game, frame, view, preview_box, item);

    const mano_rect_t import_box = {
        .x = layout->content_x,
        .y = origin + rows->import,
        .w = preview_w,
        .h = MANO_SCENE_EDIT_IMPORT_HEIGHT,
    };

    const char *import_label = TR("importImage");

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("scene-import", 12),
            import_box, import_label, strlen(import_label), NULL)) {
        mano_dialog_host_open_dialog(
            mano_game_dialogs(game), MANO_DIALOG_KIND_SCENE_IMAGE,
            "filterImages", 12U, "jpg;jpeg;png;webp", 17U);
    }
}

void mano_scene_edit_page_draw_position_rows(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_scene_state_t *view, mano_scene_t *item,
    const mano_map_t *map_data, mano_rect_t area, float origin,
    const mano_scene_edit_form_rows_t *rows) {
    const char *position = TR("scenePosition");

    mano_form_section_title(frame, area, origin + rows->position_section,
                            position, strlen(position));

    float ignored = 0.0F;

    const bool valid = parse_finite_float(view->x.data, &ignored) &&
                       parse_finite_float(view->y.data, &ignored) &&
                       parse_finite_float(view->z.data, &ignored) &&
                       parse_finite_float(view->yaw.data, &ignored);

    if (!valid) {
        const char *invalid = TR("scenePositionInvalid");

        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_SMALL_SIZE, mano_theme_error, MANO_TEXT_ALIGN_RIGHT,
            MANO_FORM_SECTION_HEIGHT, MANO_FONT_FACE_BODY);

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), invalid,
            strlen(invalid),
            (mano_rect_t){.x = area.x,
                          .y = origin + rows->position_section,
                          .w = area.w,
                          .h = MANO_FORM_SECTION_HEIGHT},
            &style);
    }

    const char *labels[3] = {TR("scenePositionX"), TR("scenePositionY"),
                             TR("scenePositionZ")};

    const char *ids[3] = {"scene-x", "scene-y", "scene-z"};
    mano_text_buffer_t *buffers[3] = {&view->x, &view->y, &view->z};

    const float tops[3] = {origin + rows->x, origin + rows->y,
                           origin + rows->z};

    for (size_t axis = 0U; axis < 3U; ++axis) {
        const mano_row_boxes_t row = mano_form_field_row_begin(
            frame, &(mano_form_field_row_t){
                       .area = area,
                       .top = tops[axis],
                       .share = {.value = 0.35F},
                       .label = labels[axis],
                       .label_size = strlen(labels[axis]),
                       .opacity = 1.0F,
                       .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
                   });

        const mano_text_input_result_t result = mano_screen_text_field(
            frame, mano_widget_key(ids[axis], strlen(ids[axis])), row.control,
            buffers[axis], 31U, 1.0F, MANO_TEXT_CHARSET_ANY);

        if (result.changed) {
            mano_scene_edit_page_apply_position(game, map_data, item, axis,
                                                buffers[axis]->data,
                                                buffers[axis]->size);
        }
    }

    const char *facing = TR("sceneFacing");

    const mano_row_boxes_t yaw_row = mano_form_field_row_begin(
        frame, &(mano_form_field_row_t){
                   .area = area,
                   .top = origin + rows->yaw,
                   .share = {.value = 0.35F},
                   .label = facing,
                   .label_size = strlen(facing),
                   .opacity = 1.0F,
                   .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
               });

    if (mano_screen_text_field(frame, mano_widget_key("scene-yaw", 9),
                               yaw_row.control, &view->yaw, 31U, 1.0F,
                               MANO_TEXT_CHARSET_ANY)
            .changed) {
        mano_scene_edit_page_apply_yaw(game, map_data, item, view->yaw.data,
                                       view->yaw.size);
    }
}

void mano_scene_edit_page_sync_scene_switch(
    const mano_game_t *game, const mano_frame_t *frame,
    mano_scene_state_t *view, const mano_map_editor_state_t *editor,
    mano_scene_t *item) {
    const bool changed = view->synced_scene != editor->scene_index;

    if (changed) {
        mano_scroll_widget_reset(mano_frame_scrolling(frame),
                                 mano_widget_key("scene-scroll", 12));

        view->synced_scene = editor->scene_index;
        view->preview_ready = false;
        view->preview_fade.current = 0.0F;
        view->preview_fade.target = 0.0F;
        memset(&view->adjacent, 0, sizeof(view->adjacent));
        view->adjacent_dropdown.open = false;
        mano_scene_edit_page_sync_fields(view, item);
    }

    if (!changed && !view->preview_ready) {
        view->preview_ready = mano_screen_host_screen_assets_ready(
            mano_game_screens_ui(game), MANO_SCREEN_SCENE_EDIT);
    }
}

void mano_scene_edit_page_handle_scene_escape(const mano_game_t *game,
                                              const mano_frame_t *frame,
                                              mano_map_editor_state_t *editor,
                                              mano_scene_state_t *view,
                                              bool blocking) {
    const mano_focus_state_t *focus = mano_frame_focus_const(frame);

    if (mano_focus_state_blocked(focus) || !mano_screen_consume_escape(frame)) {
        return;
    }

    if (blocking) {
        if (editor->adjacent_add_open && view->adjacent_modal.current >= 1.0F) {
            editor->adjacent_add_open = false;
            editor->adjacent_add_index = 0;
            view->adjacent_dropdown.open = false;
            memset(&view->adjacent, 0, sizeof(view->adjacent));
        }

        return;
    }

    if (mano_focus_state_focus_id(focus) != 0U) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
        return;
    }

    if (view->music_dropdown.open || view->adjacent_dropdown.open) {
        view->music_dropdown.open = false;
        view->adjacent_dropdown.open = false;
        return;
    }

    memset(&view->adjacent, 0, sizeof(view->adjacent));
    editor->adjacent_add_open = false;
    editor->adjacent_add_index = 0;
    mano_game_set_screen(game, MANO_SCREEN_MAP_EDIT);
}
