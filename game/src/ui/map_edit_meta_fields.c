#include "manotete/game/ui/map_edit_meta_fields.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/map_edit_page.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

#define THUMB_SIZE 160.0F
#define THUMB_IMAGE_RADIUS 9.0F
#define META_NAME_TOP MANO_FORM_ROW_GAP
#define META_BACKGROUND_LINES 7
#define META_THUMB_ROW_TOP (META_NAME_TOP + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP)
#define META_THUMB_TOP                                                         \
    (META_THUMB_ROW_TOP + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP)
#define META_MUSIC_TOP                                                         \
    (META_THUMB_TOP + THUMB_SIZE + (MANO_THEME_STROKE * 2.0F) +                \
     MANO_FORM_ROW_GAP)
#define META_SPAWN_TOP (META_MUSIC_TOP + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP)
#define META_EMPTY_GAP 8.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

typedef struct mano_map_rename_context {
    mano_game_t *game;
    mano_map_state_t *view;
    mano_map_t *map_data;
} mano_map_rename_context_t;

static mano_row_boxes_t meta_field_row(mano_frame_t *frame, mano_rect_t area,
                                       float top, const char *label) {
    const mano_form_field_row_t spec = {
        .area = area,
        .top = top,
        .share = {.value = 0.35F},
        .label = label,
        .label_size = strlen(label),
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    return mano_form_field_row_begin(frame, &spec);
}

static const char *rename_map(const char *value, size_t value_size,
                              void *user) {
    mano_map_rename_context_t *ctx = user;

    return mano_rename_map(mano_game_data(ctx->game),
                           mano_game_map_editor(ctx->game)->map_index, value,
                           value_size);
}

static void renamed_map(const char *old_id, size_t old_id_size, void *user) {
    mano_map_rename_context_t *ctx = user;

    mano_map_editor_state_t *editor = mano_game_map_editor(ctx->game);
    char old[MANO_NAME_CAPACITY];

    const size_t size =
        old_id_size < sizeof(old) - 1U ? old_id_size : sizeof(old) - 1U;

    if (old_id != NULL) {
        memcpy(old, old_id, size);
        old[size] = '\0';

        if (ctx->map_data->id != NULL && strcmp(old, ctx->map_data->id) != 0) {
            float floor = 0.0F;

            if (mano_map_floor_memory_get(&editor->floor_memory, old, &floor)) {
                (void)mano_map_floor_memory_set(&editor->floor_memory,
                                                ctx->map_data->id, floor);
            }
        }
    }

    (void)mano_ui_text_set(
        &ctx->view->name,
        ctx->map_data->name != NULL ? ctx->map_data->name : "",
        ctx->map_data->name != NULL ? strlen(ctx->map_data->name) : 0U);
}

void mano_map_edit_meta_commit_name(const mano_game_t *game,
                                    const mano_map_state_t *view,
                                    mano_map_t *map_data) {
    mano_map_rename_context_t ctx = {game, view, map_data};

    const char *stored = map_data->name != NULL ? map_data->name : "";
    const char *stored_id = map_data->id != NULL ? map_data->id : "";

    const mano_rename_commit_t commit = {
        .buffer = view->name.data,
        .capacity = view->name.capacity,
        .inline_message = mano_game_map_editor(game)->message,
        .inline_message_capacity = sizeof(mano_game_map_editor(game)->message),
        .stored = stored,
        .stored_size = strlen(stored),
        .stored_name = stored,
        .stored_name_size = strlen(stored),
        .stored_id = stored_id,
        .stored_id_size = strlen(stored_id),
        .title_key = "mapEdit",
        .title_key_size = 7U,
        .rename = rename_map,
        .succeeded = renamed_map,
        .user = &ctx,
    };

    (void)mano_form_commit_rename_field(game, &commit);
}

void mano_map_edit_meta_commit_background(const mano_game_t *game,
                                          mano_map_state_t *view,
                                          mano_map_t *map_data) {
    const char *value =
        view->background.data != NULL ? view->background.data : "";

    const char *stored =
        map_data->background != NULL ? map_data->background : "";

    view->background_edited = false;

    if (strcmp(value, stored) == 0) {
        return;
    }

    char *copy = mano_ui_text_duplicate(value, strlen(value));

    if (copy == NULL) {
        return;
    }

    free(map_data->background);
    map_data->background = copy;
    free(view->background_sync);
    view->background_sync = mano_ui_text_duplicate(value, strlen(value));
    (void)mano_store_map_save(mano_game_data(game), map_data);
}

mano_map_meta_heights_t mano_map_edit_meta_measure(
    const mano_frame_t *frame, const mano_map_t *map_data, const char *message,
    size_t message_size, mano_rect_t area, float muted_height) {
    const mano_text_style_t background_style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float line_height = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)),
        &background_style);

    const float background_box_height =
        ((float)META_BACKGROUND_LINES * line_height) +
        (2.0F * MANO_TEXT_BOX_PADDING_Y);

    float background_top = META_SPAWN_TOP + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;

    if (map_data->scenes.count == 0U) {
        background_top = META_MUSIC_TOP + MANO_ROW_HEIGHT + META_EMPTY_GAP +
                         muted_height + MANO_FORM_ROW_GAP;
    }

    float content_height =
        background_top + MANO_ROW_HEIGHT + background_box_height;

    const float message_height =
        message_size > 0U
            ? mano_text_engine_measure_height(
                  mano_surface_painter_text(mano_frame_surfaces(frame)),
                  message, message_size, &background_style, area.w)
            : 0.0F;

    const float message_top = content_height + MANO_FORM_ROW_GAP;

    if (message_size > 0U) {
        content_height += MANO_FORM_ROW_GAP + message_height;
    }

    return (mano_map_meta_heights_t){
        .background_box_height = background_box_height,
        .background_top = background_top,
        .content_height = content_height,
        .message_top = message_top,
        .message_height = message_height,
    };
}

void mano_map_edit_meta_draw_name(const mano_game_t *game,
                                  const mano_frame_t *frame,
                                  const mano_map_state_t *view,
                                  mano_map_t *map_data, mano_rect_t area,
                                  float top) {
    const char *label = TR("mapName");
    const mano_row_boxes_t row =
        meta_field_row(frame, area, top + META_NAME_TOP, label);

    const mano_text_input_result_t result = mano_screen_text_field(
        frame, mano_widget_key("map-name", 8), row.control, &view->name,
        MANO_NAME_CAPACITY - 1U, 1.0F, MANO_TEXT_CHARSET_ANY);

    if (result.submitted) {
        (void)mano_frame_consume_key(frame, SDLK_RETURN);
        (void)mano_frame_consume_key(frame, SDLK_KP_ENTER);
    }

    if (result.submitted || !result.focused) {
        mano_map_edit_meta_commit_name(game, view, map_data);
    }
}

void mano_map_edit_meta_draw_thumb(const mano_game_t *game,
                                   const mano_frame_t *frame,
                                   const mano_map_state_t *view,
                                   const mano_map_t *map_data, mano_rect_t area,
                                   float top, bool assets_ready) {
    const char *label = TR("mapThumbnail");
    const char *upload = TR("mapUploadThumbnail");
    const mano_row_boxes_t row =
        meta_field_row(frame, area, top + META_THUMB_ROW_TOP, label);

    const float upload_width = mano_screen_button_width(
        frame, upload, strlen(upload),
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_ROW_HEIGHT});

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("map-thumb-upload",
                            sizeof("map-thumb-upload") - 1U),
            (mano_rect_t){.x = row.control.x,
                          .y = row.control.y,
                          .w = upload_width,
                          .h = MANO_ROW_HEIGHT},
            upload, strlen(upload), NULL)) {
        mano_dialog_host_open_dialog(
            mano_game_dialogs(game), MANO_DIALOG_KIND_MAP_THUMBNAIL,
            "filterImages", 12U, "jpg;jpeg;png;webp", 17U);
    }

    const mano_rect_t thumb = {
        .x = area.x,
        .y = top + META_THUMB_TOP,
        .w = THUMB_SIZE + (MANO_THEME_STROKE * 2.0F),
        .h = THUMB_SIZE + (MANO_THEME_STROKE * 2.0F),
    };

    const mano_corners_t radius = mano_uniform_corners(MANO_THEME_CARD_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, thumb, mano_theme_surface, radius);

    mano_draw_list_stroke(draw, thumb, mano_theme_border, radius,
                          MANO_THEME_STROKE);

    if (!assets_ready) {
        const char *loading = TR("loadingTitle");

        mano_screen_label(frame,
                          mano_rect_inset_uniform(thumb, MANO_THEME_STROKE),
                          loading, strlen(loading), MANO_THEME_BODY_SIZE,
                          mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);

        return;
    }

    const mano_image_t asset =
        map_data->thumbnail != NULL
            ? mano_screen_host_load_image(mano_game_screens_ui(game),
                                          map_data->thumbnail,
                                          strlen(map_data->thumbnail))
            : (mano_image_t){
                  .texture = MANO_TEXTURE_NONE, .width = 0, .height = 0};

    const mano_image_style_t style = {
        .tint = mano_color_scaled_alpha(mano_color_rgb(0xFFFFFFU, 255U),
                                        view->canvas_fade.current),
        .radius = mano_uniform_corners(THUMB_IMAGE_RADIUS),
        .cover = true,
    };

    mano_screen_draw_image(frame, &asset,
                           mano_rect_inset_uniform(thumb, MANO_THEME_STROKE),
                           style);
}

void mano_map_edit_meta_draw_music(const mano_frame_t *frame,
                                   mano_map_editor_state_t *editor,
                                   mano_rect_t area, float top) {
    const char *label = TR("mapMusic");
    const char *manage = TR("mapManageMusic");
    const mano_row_boxes_t row =
        meta_field_row(frame, area, top + META_MUSIC_TOP, label);

    const float manage_width = mano_screen_button_width(
        frame, manage, strlen(manage),
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_ROW_HEIGHT});

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("map-music-manage", 16),
            (mano_rect_t){.x = mano_rect_right(row.control) - manage_width,
                          .y = row.control.y,
                          .w = manage_width,
                          .h = MANO_ROW_HEIGHT},
            manage, strlen(manage), NULL)) {
        editor->music_modal_open = true;
    }
}

static void on_spawn_pick(int index, void *user) {
    struct {
        mano_game_t *game;
        mano_map_t *map_data;
    } *ctx = user;

    if (index < 0 || (size_t)index >= ctx->map_data->scenes.count) {
        return;
    }

    ctx->map_data->has_spawn_scene = true;
    ctx->map_data->spawn_scene = index;
    (void)mano_store_map_save(mano_game_data(ctx->game), ctx->map_data);
}

void mano_map_edit_meta_draw_spawn(const mano_game_t *game,
                                   const mano_frame_t *frame,
                                   mano_map_state_t *view, mano_map_t *map_data,
                                   const mano_panel_block_t *covered,
                                   mano_rect_t area, float top,
                                   float muted_height) {
    if (map_data->scenes.count == 0U) {
        const char *hint = TR("mapNoScenes");

        mano_screen_label(frame,
                          (mano_rect_t){.x = area.x,
                                        .y = top + META_MUSIC_TOP +
                                             MANO_ROW_HEIGHT + META_EMPTY_GAP,
                                        .w = area.w,
                                        .h = muted_height},
                          hint, strlen(hint), MANO_THEME_BODY_SIZE,
                          mano_theme_secondary, MANO_TEXT_ALIGN_LEFT);

        return;
    }

    const char *label = TR("mapSpawnPoint");
    const mano_row_boxes_t row =
        meta_field_row(frame, area, top + META_SPAWN_TOP, label);

    const size_t count = map_data->scenes.count;
    const char **options = calloc(count, sizeof(*options));

    if (options == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        options[index] = map_data->scenes.items[index].name != NULL
                             ? map_data->scenes.items[index].name
                             : "";
    }

    int selected = map_data->has_spawn_scene ? map_data->spawn_scene : 0;

    if (selected < 0 || (size_t)selected >= count) {
        selected = 0;
    }

    mano_dropdown_state_t state = {.open = view->spawn_open,
                                   .has_selected = true,
                                   .selected = (size_t)selected};

    struct {
        mano_game_t *game;
        mano_map_t *map_data;
    } ctx = {game, map_data};

    mano_form_dropdown_field(frame, mano_widget_key("dd-spawn", 8), row.control,
                             options, count, &state, on_spawn_pick, &ctx, true,
                             1.0F);

    (void)covered;
    view->spawn_open = state.open;
    free(options);
}

void mano_map_edit_meta_draw_background(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        mano_map_state_t *view,
                                        mano_map_t *map_data, mano_rect_t area,
                                        float top, float background_top,
                                        float box_height) {
    const char *stored =
        map_data->background != NULL ? map_data->background : "";

    if (view->background_sync == NULL ||
        strcmp(view->background_sync, stored) != 0) {
        (void)mano_ui_text_set(&view->background, stored, strlen(stored));
        free(view->background_sync);
        view->background_sync = mano_ui_text_duplicate(stored, strlen(stored));
        free(view->background_edit_text);

        view->background_edit_text =
            mano_ui_text_duplicate(stored, strlen(stored));

        view->background_edited = false;
    }

    const char *label = TR("mapBackground");

    mano_screen_field_label(frame,
                            (mano_rect_t){.x = area.x,
                                          .y = top + background_top,
                                          .w = area.w,
                                          .h = MANO_ROW_HEIGHT},
                            label, strlen(label), 1.0F,
                            MANO_SCREEN_FIELD_CAPTION_SHIFT);

    if (view->background_edit_text == NULL) {
        view->background_edit_text = mano_ui_text_duplicate("", 0U);
    }

    char *edit = view->background_edit_text;
    const size_t edit_capacity = edit != NULL ? strlen(edit) + 1U : 1U;

    mano_text_buffer_t edit_buffer = {.data = edit,
                                      .size = edit != NULL ? strlen(edit) : 0U,
                                      .capacity = edit_capacity};

    const mano_text_input_result_t result = mano_text_area_widget_text_area(
        mano_frame_text_areas(frame),
        mano_widget_key("map-background", sizeof("map-background") - 1U),
        (mano_rect_t){.x = area.x,
                      .y = top + background_top + MANO_ROW_HEIGHT,
                      .w = area.w,
                      .h = box_height},
        &edit_buffer, MANO_MAP_BACKGROUND_CAPACITY - 1U, true, 1.0F);

    view->background_edit_text = edit_buffer.data;

    if (result.changed) {
        (void)mano_ui_text_set(&view->background, edit_buffer.data,
                               edit_buffer.size);

        view->background_edited = true;
    }

    if (view->background_edited && !result.focused) {
        mano_map_edit_meta_commit_background(game, view, map_data);
    }
}
