#include "manotete/game/ui/play_items_backpack_helpers.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_BACKPACK_SPLIT_GAP 16.0F
#define MANO_PLAY_BACKPACK_NAME_HEIGHT 38.0F
#define MANO_PLAY_BACKPACK_GIVE_GAP 16.0F
#define MANO_PLAY_BACKPACK_THUMB_IDLE_ALPHA 0.55F
#define MANO_PLAY_BACKPACK_THUMB_HOVER_LIFT 0.25F
#define MANO_PLAY_BACKPACK_THUMB_PRESS_DROP 0.25F

static const mano_color_t mano_play_item_picture_tint = {
    255U,
    255U,
    255U,
    255U,
};

mano_texture_id_t
mano_play_items_backpack_texture(const mano_game_t *game,
                                 const mano_play_driver_t *driver,
                                 const mano_item_definition_t *entry) {
    if (driver == NULL || entry == NULL || !entry->has_image) {
        return MANO_TEXTURE_NONE;
    }

    const mano_text_result_t path =
        mano_play_driver_item_image_path(driver, entry->image_hash.bytes);

    if (path.status != MANO_OK || path.text == NULL || path.text[0] == '\0') {
        free(path.text);
        return MANO_TEXTURE_NONE;
    }

    const mano_texture_id_t texture = mano_asset_cache_texture(
        mano_game_assets(game), path.text, strlen(path.text));

    free(path.text);
    return texture;
}

float mano_play_items_backpack_aspect(const mano_game_t *game,
                                      mano_texture_id_t texture) {
    if (texture == MANO_TEXTURE_NONE) {
        return 0.0F;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size(mano_game_gpu(game), texture);

    if (size.width <= 0 || size.height <= 0) {
        return 0.0F;
    }

    return (float)size.width / (float)size.height;
}

mano_play_items_picture_t
mano_play_items_backpack_resolve_picture(const mano_game_t *game,
                                         const mano_play_driver_t *driver,
                                         const mano_item_definition_t *entry) {
    const mano_texture_id_t texture =
        mano_play_items_backpack_texture(game, driver, entry);

    return (mano_play_items_picture_t){
        .texture = texture,
        .aspect = mano_play_items_backpack_aspect(game, texture),
    };
}

void mano_play_items_backpack_draw_picture(const mano_frame_t *frame,
                                           mano_play_items_picture_t picture,
                                           mano_rect_t box, float opacity) {
    if (picture.texture == MANO_TEXTURE_NONE || picture.aspect <= 0.0F) {
        return;
    }

    const mano_image_style_t style = {
        .tint = mano_color_scaled_alpha(mano_play_item_picture_tint, opacity),
        .radius = mano_uniform_corners(0.0F),
        .cover = false,
    };

    mano_draw_list_image(
        mano_surface_painter_draw(mano_frame_surfaces(frame)), picture.texture,
        mano_contain_rect(box, picture.aspect), style, picture.aspect);
}

bool mano_play_items_backpack_draw_thumb(const mano_frame_t *frame,
                                         const mano_item_definition_t *item,
                                         mano_play_items_picture_t picture,
                                         mano_rect_t box,
                                         mano_play_items_thumb_look_t look) {
    const mano_widget_id_t id = mano_widget_key_index(
        "play-backpack-item", sizeof("play-backpack-item") - 1U, item->id);

    mano_widget_state_t *widget = mano_frame_state(frame, id);

    const bool pressed =
        mano_widget_pressable(frame, id, box, widget, look.enabled);

    const float blend = mano_widget_approach_select(
        frame, widget, look.selected && look.enabled, MANO_HOVER_SPEED);

    mano_widget_approach_hover(frame, widget,
                               mano_frame_hot(frame, box) && look.enabled);

    float alpha = MANO_PLAY_BACKPACK_THUMB_IDLE_ALPHA +
                  ((1.0F - MANO_PLAY_BACKPACK_THUMB_IDLE_ALPHA) * blend);

    alpha += widget->hover * MANO_PLAY_BACKPACK_THUMB_HOVER_LIFT;
    alpha -= widget->press * MANO_PLAY_BACKPACK_THUMB_PRESS_DROP;
    alpha = fminf(1.0F, fmaxf(0.0F, alpha)) * look.opacity;

    mano_play_items_backpack_draw_picture(frame, picture, box, alpha);
    return pressed;
}

void mano_play_items_backpack_draw_text(const mano_frame_t *frame,
                                        const mano_item_definition_t *item,
                                        mano_rect_t pane, float opacity) {
    const char *name = item->name != NULL ? item->name : "";

    const char *description =
        item->description != NULL ? item->description : "";

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    mano_text_style_t name_style = mano_make_text_style(
        (int)MANO_THEME_TITLE_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_PLAY_BACKPACK_NAME_HEIGHT,
        MANO_FONT_FACE_TITLE);

    name_style.ellipsis = true;

    const mano_rect_t name_box = {
        pane.x,
        pane.y,
        pane.w,
        MANO_PLAY_BACKPACK_NAME_HEIGHT,
    };

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          name, strlen(name), name_box, &name_style);

    const mano_rect_t body = {
        pane.x,
        pane.y + MANO_PLAY_BACKPACK_NAME_HEIGHT + MANO_PLAY_BACKPACK_SPLIT_GAP,
        pane.w,
        fmaxf(1.0F, pane.h - MANO_PLAY_BACKPACK_NAME_HEIGHT -
                        MANO_PLAY_BACKPACK_SPLIT_GAP),
    };

    mano_text_style_t body_style = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, 26.0F, MANO_FONT_FACE_BODY);

    body_style.wrap = true;

    const float content_height = mano_text_engine_measure_height(
        (mano_text_engine_t *)engine, description, strlen(description),
        &body_style, body.w);

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-backpack-text-scroll", sizeof("play-backpack-text-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, body, content_height);

    const mano_rect_t text_box = {
        body.x,
        body.y - offset,
        body.w,
        content_height,
    };

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          description, strlen(description), text_box,
                          &body_style);

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);
}

bool mano_play_items_backpack_draw_give_row(const mano_frame_t *frame,
                                            const mano_play_player_t *player,
                                            mano_rect_t row, bool enabled,
                                            float opacity) {
    const mano_widget_id_t id = mano_widget_key_index(
        "play-backpack-give-row", sizeof("play-backpack-give-row") - 1U,
        player->info.id);

    const bool pressed =
        mano_play_row_face(frame, id, row, enabled, false, opacity);

    const mano_rect_t name_box = {
        row.x + MANO_PLAY_BACKPACK_GIVE_GAP,
        row.y,
        fmaxf(1.0F, (row.w * 0.5F) - MANO_PLAY_BACKPACK_GIVE_GAP),
        row.h,
    };

    const mano_rect_t character_box = {
        mano_rect_right(name_box) + MANO_PLAY_BACKPACK_GIVE_GAP,
        row.y,
        fmaxf(1.0F, mano_rect_right(row) - mano_rect_right(name_box) -
                        (MANO_PLAY_BACKPACK_GIVE_GAP * 2.0F)),
        row.h,
    };

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    mano_text_style_t name_style = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, row.h, MANO_FONT_FACE_BODY);

    name_style.ellipsis = true;
    const char *player_name = mano_play_display_player_name(player);

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          player_name, strlen(player_name), name_box,
                          &name_style);

    mano_text_style_t character_style = mano_make_text_style(
        (int)MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_RIGHT, row.h, MANO_FONT_FACE_BODY);

    character_style.ellipsis = true;
    const char *character_name = mano_play_display_character_name(player);

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          character_name, strlen(character_name), character_box,
                          &character_style);

    return pressed;
}

bool mano_play_items_backpack_draw_give_cancel(const mano_frame_t *frame,
                                               mano_rect_t footer, bool ready,
                                               float alpha) {
    const char *cancel = mano_play_tr("commonCancel");

    const mano_button_metrics_t metrics = {
        .size = (int)MANO_THEME_BODY_SIZE,
        .height = MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const float cancel_width =
        mano_screen_button_width(frame, cancel, strlen(cancel), metrics);

    const mano_rect_t cancel_box = {
        mano_rect_right(footer) - cancel_width,
        footer.y,
        cancel_width,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const mano_button_style_t style = {
        .alpha = alpha,
        .disabled = !ready,
    };

    return mano_button_widget_button(
               mano_frame_buttons(frame),
               mano_widget_key("play-backpack-give-cancel",
                               sizeof("play-backpack-give-cancel") - 1U),
               cancel_box, cancel, strlen(cancel), &style) &&
           ready;
}
