#include "manotete/game/ui/character_edit_presets_modal_list.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/preset_name_list.h"
#include "manotete/game/ui/screen.h"

#define LIST_ROW_GAP 4.0F
#define LIST_INSET 8.0F
#define LIST_PADDING 6.0F
#define LIST_GAP 10.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

typedef struct mano_preset_list_ctx {
    mano_frame_t *frame;
    mano_character_t *entry;
    mano_character_state_t *view;
} mano_preset_list_ctx_t;

static void on_add(void *user) {
    mano_preset_list_ctx_t *ctx = user;

    if (mano_character_preset_add(ctx->entry) != NULL) {
        ctx->view->preset_index = mano_character_preset_count(ctx->entry) - 1U;
        mano_character_edit_reset_preset_editors(ctx->frame);
    }
}

static void on_remove(void *user, size_t index) {
    mano_preset_list_ctx_t *ctx = user;
    (void)mano_character_preset_remove(ctx->entry, index);

    if (ctx->view->preset_index >= mano_character_preset_count(ctx->entry)) {
        ctx->view->preset_index =
            mano_character_preset_count(ctx->entry) > 0U
                ? mano_character_preset_count(ctx->entry) - 1U
                : 0U;
    }
}

void mano_character_edit_draw_preset_names(
    const mano_game_t *game, const mano_frame_t *frame, mano_character_t *entry,
    const mano_character_state_t *view, mano_rect_t content, float body_bottom,
    bool ready, float alpha, bool *has_pressed, size_t *pressed_index) {
    (void)game;
    *has_pressed = false;
    *pressed_index = 0U;
    const size_t count = mano_character_preset_count(entry);
    mano_preset_list_ctx_t ctx = {frame, entry, view};

    const mano_preset_name_actions_t actions = {
        .add = on_add,
        .remove = on_remove,
        .select = NULL,
        .user = &ctx,
    };

    const mano_rect_t delete_box = mano_preset_name_list_draw_buttons(
        frame, &entry->presets, view->preset_index, content, body_bottom, ready,
        alpha, &actions);

    const float frame_top = content.y + MANO_ROW_HEIGHT + LIST_GAP;

    const mano_rect_t frame_box = {
        content.x,
        frame_top,
        content.w,
        fmaxf(0.0F, delete_box.y - LIST_GAP - frame_top),
    };

    const mano_panel_look_t look = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
        .radius = MANO_THEME_CARD_RADIUS,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), frame_box,
                                       look, alpha);

    const mano_rect_t list_box = {
        frame_box.x + LIST_PADDING,
        frame_box.y + LIST_PADDING,
        fmaxf(0.0F, frame_box.w - (LIST_PADDING * 2.0F)),
        fmaxf(0.0F, frame_box.h - (LIST_PADDING * 2.0F)),
    };

    if (count == 0U) {
        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_SMALL_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_LEFT,
            0.0F, MANO_FONT_FACE_BODY);

        const float empty_line = mano_text_engine_line_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

        const char *empty = TR("presetsEmpty");

        mano_screen_label(
            frame,
            (mano_rect_t){list_box.x + LIST_INSET, list_box.y,
                          fmaxf(0.0F, list_box.w - (LIST_INSET * 2.0F)),
                          empty_line},
            empty, empty != NULL ? strlen(empty) : 0U, MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, alpha),
            MANO_TEXT_ALIGN_LEFT);

        return;
    }

    const float row_pitch = MANO_ROW_HEIGHT + LIST_ROW_GAP;
    const float rows_height = (float)count * row_pitch;
    const mano_widget_id_t scroll_id = mano_widget_key("presets-scroll", 14U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, list_box, rows_height);

    const float row_width = mano_scroll_content_width(list_box, rows_height);

    for (size_t index = 0U; index < count; ++index) {
        const mano_preset_t *item =
            mano_character_preset_const_at(entry, index);

        const char *name = item != NULL && item->name != NULL ? item->name : "";

        const mano_rect_t row = {
            list_box.x,
            list_box.y + ((float)index * row_pitch) - offset,
            row_width,
            MANO_ROW_HEIGHT,
        };

        if (mano_preset_name_list_draw_row(
                frame, row, index, name, strlen(name),
                index == view->preset_index, alpha, ready)) {
            *has_pressed = true;
            *pressed_index = index;
        }
    }

    const mano_scroll_view_t view_args = {rows_height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                list_box, view_args, alpha);
}
