#include "manotete/game/ui/play_shared.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/stage_motion.h"

#define MANO_PLAY_PAGE_PADDING_X 20.0F
#define MANO_PLAY_PAGE_PADDING_Y 18.0F
#define MANO_PLAY_HEADER_HEIGHT 40.0F
#define MANO_PLAY_OVERLAY_BODY_GAP 12.0F
#define MANO_PLAY_EMPTY_LINE_HEIGHT 28.0F
#define MANO_PLAY_TEXT_SHADOW_OFFSET 1.0F

// Plain constant colors: the engine's rgb helper is a function, so the module
// owns the constants instead of trying to initialise a static with a call.
const mano_color_t mano_play_stage_fill = {8U, 8U, 12U, 255U};
const mano_color_t mano_play_overlay_dim = {0U, 0U, 0U, 192U};
const mano_color_t mano_play_modal_dim = {0U, 0U, 0U, 179U};
const mano_color_t mano_play_chat_divider = {255U, 255U, 255U, 16U};

uint64_t mano_play_label_key_seed(void) { return 14695981039346656037ULL; }

uint64_t mano_play_label_key_value(uint64_t key, uint64_t value) {
    for (size_t index = 0; index < 8; ++index) {
        key ^= (value >> (index * 8)) & 0xFFULL;
        key *= 1099511628211ULL;
    }

    return key;
}

uint64_t mano_play_label_key_text(uint64_t key, const char *text, size_t size) {
    for (size_t index = 0; index < size; ++index) {
        key ^= (unsigned char)text[index];
        key *= 1099511628211ULL;
    }

    return key ^= size;
}

mano_status_t mano_play_text_set(mano_text_buffer_t *text, const char *value,
                                 size_t size) {
    if (text == NULL || (value == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (value == NULL || size == 0U) {
        mano_play_text_clear(text);
        return MANO_OK;
    }

    if (text->capacity < size + 1U) {
        char *block = realloc(text->data, size + 1U);

        if (block == NULL) {
            return MANO_ERR_ALLOC;
        }

        text->data = block;
        text->capacity = size + 1U;
    }

    memcpy(text->data, value, size);
    text->data[size] = '\0';
    text->size = size;

    return MANO_OK;
}

void mano_play_text_clear(mano_text_buffer_t *text) {
    if (text == NULL) {
        return;
    }

    text->size = 0;

    if (text->data != NULL) {
        text->data[0] = '\0';
    }
}

void mano_play_text_release(mano_text_buffer_t *text) {
    if (text == NULL) {
        return;
    }

    free(text->data);
    text->data = NULL;
    text->size = 0;
    text->capacity = 0;
}

const char *mano_play_text_cstr(const mano_text_buffer_t *text) {
    return text != NULL && text->data != NULL ? text->data : "";
}

mano_status_t mano_play_text_format(mano_text_buffer_t *text, const char *key,
                                    ...) {
    va_list args;
    va_start(args, key);

    mano_text_result_t result =
        mano_locale_format_va(mano_locale_instance(), key, args);

    va_end(args);

    if (result.status != MANO_OK || result.text == NULL) {
        return result.status == MANO_OK ? MANO_ERR_ALLOC : result.status;
    }

    mano_status_t status =
        mano_play_text_set(text, result.text, strlen(result.text));

    free(result.text);

    return status;
}

const char *mano_play_tr(const char *key) {
    if (key == NULL) {
        return "";
    }

    const char *text = mano_locale_tr(mano_locale_instance(), key, strlen(key));

    return text != NULL ? text : "";
}

void mano_play_fade_sync(mano_fade_t *fade, bool open) {
    if (fade != NULL) {
        fade->target = open ? 1.0F : 0.0F;
    }
}

float mano_play_fade_advance(mano_fade_t *fade, float delta) {
    if (fade == NULL) {
        return 0.0F;
    }

    const float step = delta * fade->speed;

    if (fade->current < fade->target) {
        fade->current = fminf(fade->target, fade->current + step);
    } else if (fade->current > fade->target) {
        fade->current = fmaxf(fade->target, fade->current - step);
    }

    return fade->current;
}

bool mano_play_fade_visible(const mano_fade_t *fade) {
    return fade != NULL && fade->current > 0.0F;
}

bool mano_play_fade_revealed(const mano_fade_t *fade) {
    return fade != NULL && fade->target > 0.5F && fade->current >= 0.999F;
}

void mano_play_fade_reset(mano_fade_t *fade) {
    if (fade != NULL) {
        fade->current = 0.0F;
        fade->target = 0.0F;
    }
}

mano_rect_t mano_play_overlay_body(const mano_frame_t *frame) {
    const mano_rect_t area =
        mano_frame_metrics_viewport(mano_frame_metrics_of_const(frame));

    return (mano_rect_t){
        .x = area.x + MANO_PLAY_PAGE_PADDING_X,
        .y = area.y + MANO_PLAY_HEADER_HEIGHT + MANO_PLAY_OVERLAY_BODY_GAP,
        .w = fmaxf(0.0F, area.w - (MANO_PLAY_PAGE_PADDING_X * 2.0F)),
        .h = fmaxf(0.0F, area.h - MANO_PLAY_HEADER_HEIGHT -
                             MANO_PLAY_OVERLAY_BODY_GAP -
                             MANO_PLAY_PAGE_PADDING_Y),
    };
}

float mano_play_button_width(const mano_frame_t *frame, const char *label,
                             size_t size) {
    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float measured = mano_text_engine_measure(
        mano_surface_painter_text(mano_frame_surfaces(frame)), label, size,
        &style);

    return measured + 34.0F;
}

float mano_play_label(const mano_frame_t *frame, mano_rect_t box,
                      const char *text, size_t size, int font_size,
                      mano_color_t tint, mano_text_align_t align) {
    const mano_text_style_t style =
        mano_make_text_style(font_size, tint, align, 0.0F, MANO_FONT_FACE_BODY);

    return mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)),
        mano_surface_painter_draw(mano_frame_surfaces(frame)), text, size, box,
        &style);
}

float mano_play_label_elided(const mano_frame_t *frame, mano_rect_t box,
                             const char *text, size_t size, int font_size,
                             mano_color_t tint, mano_text_align_t align) {
    const mano_text_style_t style = mano_make_text_style(
        font_size, tint, align, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    char *shortened = NULL;

    if (mano_text_engine_elide(
            mano_surface_painter_text(mano_frame_surfaces(frame)), text, size,
            &style, box.w, MANO_TEXT_ELIDE_END, &shortened) == MANO_OK &&
        shortened != NULL) {
        const float height = mano_play_label(
            frame, box, shortened, strlen(shortened), font_size, tint, align);

        free(shortened);
        return height;
    }

    free(shortened);
    return mano_play_label(frame, box, text, size, font_size, tint, align);
}

void mano_play_text_shadow(const mano_frame_t *frame, const char *text,
                           size_t size, mano_rect_t box,
                           const mano_text_style_t *style, float alpha) {
    if (style == NULL || alpha <= 0.0F) {
        return;
    }

    mano_text_style_t shadow = *style;
    shadow.tint = mano_color_rgb(0U, (uint8_t)(255.0F * alpha));

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          text, size,
                          mano_rect_offset(box, MANO_PLAY_TEXT_SHADOW_OFFSET,
                                           MANO_PLAY_TEXT_SHADOW_OFFSET),
                          &shadow);
}

void mano_play_pane_face(const mano_frame_t *frame, mano_rect_t pane,
                         float opacity) {
    const mano_corners_t radius = mano_uniform_corners(MANO_THEME_CARD_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(
        draw, pane, mano_color_scaled_alpha(mano_theme_control, opacity),
        radius);

    mano_draw_list_stroke(draw, pane,
                          mano_color_scaled_alpha(mano_theme_border, opacity),
                          radius, MANO_THEME_STROKE);
}

bool mano_play_row_face(const mano_frame_t *frame, mano_widget_id_t id,
                        mano_rect_t box, bool enabled, bool selected,
                        float opacity) {
    mano_widget_state_t *state = mano_frame_state(frame, id);

    if (state != NULL) {
        state->select = mano_anim_approach(
            state->select,
            (mano_anim_glide_t){
                .target = selected && enabled ? 1.0F : 0.0F,
                .speed = MANO_HOVER_SPEED,
            },
            mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
    }

    const float blend = state != NULL ? state->select : 0.0F;

    const mano_color_t face =
        mano_color_mix(mano_theme_control, mano_theme_selected, blend);

    const mano_color_t line =
        mano_color_mix(mano_theme_border, mano_theme_border_strong, blend);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, box,
                                mano_color_scaled_alpha(face, opacity), radius);

    mano_draw_list_stroke(draw, box, mano_color_scaled_alpha(line, opacity),
                          radius, MANO_THEME_STROKE);

    const mano_button_style_t style = {
        .disabled = !enabled,
        .alpha = opacity,
        .face_alpha = 0.0F,
    };

    return mano_button_widget_button(mano_frame_buttons(frame), id, box, NULL,
                                     0U, &style);
}

float mano_play_empty_state(const mano_frame_t *frame, mano_rect_t body,
                            const char *text, size_t size, float opacity) {
    return mano_play_label(
        frame,
        (mano_rect_t){
            .x = body.x,
            .y = body.y,
            .w = body.w,
            .h = MANO_PLAY_EMPTY_LINE_HEIGHT,
        },
        text, size, (int)MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT);
}

void mano_play_scroll_reset_when_hidden(const mano_frame_t *frame,
                                        const mano_fade_t *fade, bool open,
                                        mano_widget_id_t id) {
    if (!open && !mano_play_fade_visible(fade)) {
        mano_scroll_widget_reset(mano_frame_scrolling(frame), id);
    }
}

mano_status_t mano_play_elided(const mano_frame_t *frame, const char *text,
                               size_t size, int font_size, float width,
                               char **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const mano_text_style_t style = mano_play_measure_style(font_size);

    return mano_text_engine_elide(
        mano_surface_painter_text(mano_frame_surfaces(frame)), text, size,
        &style, width, MANO_TEXT_ELIDE_END, out);
}

mano_text_style_t mano_play_measure_style(int size) {
    return mano_make_text_style(size, mano_color_rgb(0U, 255U),
                                MANO_TEXT_ALIGN_LEFT, 0.0F,
                                MANO_FONT_FACE_BODY);
}

float mano_bots_appear_offset(float age) {
    if (age >= MANO_BOTS_APPEAR_SECONDS) {
        return 0.0F;
    }

    const float decay = expf(-MANO_BOTS_SPRING_OMEGA * age);

    return MANO_BOTS_APPEAR_SLIDE * (1.0F + MANO_BOTS_SPRING_OMEGA * age) *
           decay;
}

float mano_bots_appear_alpha(float age) {
    return fminf(1.0F, age / MANO_BOTS_APPEAR_FADE_SECONDS);
}

bool mano_play_chat_blocked(const mano_play_view_t *state) {
    return mano_play_any_layer_open(state);
}

bool mano_play_layers_visible(const mano_play_view_t *state) {
    return mano_play_any_layer_visible(state);
}

bool mano_play_menu_open(const mano_play_view_t *state) {
    return mano_play_any_layer_open_of_kind(state, MANO_PLAY_LAYER_MENU);
}

bool mano_play_room_role(const mano_play_player_t *player) {
    return player->info.virtual_role != 0;
}

bool mano_play_observer_role(const mano_play_player_t *player) {
    return player->info.observer != 0;
}

bool mano_play_listed_player(const mano_play_player_t *player) {
    return mano_play_listed(player);
}

bool mano_play_present_character(const mano_play_room_t *room,
                                 const mano_play_player_t *player) {
    int32_t scene = 0;

    return mano_play_room_current_scene(room, &scene) &&
           player->info.in_game != 0 && !mano_play_observer_role(player) &&
           player->info.scene == scene;
}

const char *mano_play_display_character_name(const mano_play_player_t *player) {
    if (mano_play_observer_role(player)) {
        return mano_play_tr("roleObserver");
    }

    if (player->info.in_game == 0) {
        return mano_play_tr("characterNone");
    }

    if (player->character.name != NULL && player->character.name[0] != '\0') {
        return player->character.name;
    }

    return player->info.character_name;
}

const char *mano_play_display_player_name(const mano_play_player_t *player) {
    if (mano_play_room_role(player)) {
        return mano_play_tr("roleUnclaimed");
    }

    return player->info.nickname;
}

mano_play_modal_list_layout_t
mano_play_modal_list_layout(mano_play_modal_layout_input_t input) {
    const float available = input.viewport_height - (input.margin * 2.0F) -
                            input.dialog_overhead - input.fixed_body;

    const float list_height =
        input.clamp_to_viewport
            ? fminf(input.rows_height, fmaxf(0.0F, available))
            : input.rows_height;

    const float list_top = input.content_y + input.header_height;

    return (mano_play_modal_list_layout_t){
        .height = input.dialog_overhead + input.fixed_body + list_height,
        .list_height = list_height,
        .list_y = list_top,
        .footer_top = list_top + list_height + input.footer_gap,
    };
}

bool mano_play_resolve_stage_image(const mano_game_t *game, const char *path,
                                   size_t path_size,
                                   mano_play_stage_image_t *out) {
    if (out == NULL) {
        return false;
    }

    memset(out, 0, sizeof(*out));

    if (path == NULL || path_size == 0U) {
        return false;
    }

    const mano_texture_id_t texture = mano_game_resolve_texture(game, path);

    if (texture == MANO_TEXTURE_NONE) {
        return false;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size(mano_game_gpu(game), texture);

    if (size.width <= 0 || size.height <= 0) {
        return false;
    }

    out->texture = texture;
    out->width = (float)size.width;
    out->height = (float)size.height;
    return true;
}

void mano_play_draw_stage_background(const mano_frame_t *frame,
                                     mano_play_stage_image_t background) {
    if (background.texture == MANO_TEXTURE_NONE || background.width <= 0.0F ||
        background.height <= 0.0F) {
        return;
    }

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const float image_aspect = background.width / background.height;

    const float view_aspect =
        viewport.h > 0.0F ? viewport.w / viewport.h : 1.0F;

    mano_rect_t box = viewport;

    if (image_aspect > view_aspect) {
        const float width = viewport.h * image_aspect;
        box.x = viewport.x + (viewport.w - width) * 0.5F;
        box.w = width;
    } else {
        const float height = viewport.w / image_aspect;
        box.y = viewport.y + (viewport.h - height) * 0.5F;
        box.h = height;
    }

    const mano_image_style_t style = {
        .tint = mano_color_rgb(0xFFFFFFU, 255U),
        .radius = mano_uniform_corners(0.0F),
        .cover = false,
    };

    mano_draw_list_image(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                         background.texture, box, style, image_aspect);
}
