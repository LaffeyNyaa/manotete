#include "manotete/game/ui/menu_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/github_icon_embedded.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_flow.h"

#define MANO_MENU_BUTTON_HEIGHT 46.0F
#define MANO_MENU_BUTTON_STEP 56.0F
#define MANO_MENU_FIRST_ROW_MARGIN 10.0F
#define MANO_MENU_FONT 20
#define MANO_MENU_FACE_ALPHA 0.5F
#define MANO_MENU_ICON_SIZE 20.0F
#define MANO_MENU_ICON_GAP 8.0F

static const char repository_url[] = "https://github.com/LaffeyNyaa/manotete";

static float column_top(float bottom, size_t count) {
    return bottom - ((float)count * MANO_MENU_BUTTON_STEP) +
           MANO_MENU_FIRST_ROW_MARGIN;
}

float mano_menu_page_version_top(float height) {
    return height - MANO_MENU_PAGE_COLUMN_MARGIN -
           MANO_MENU_PAGE_VERSION_HEIGHT;
}

void mano_menu_page_enter_settings(mano_game_t *game) {
    mano_game_save_settings(game);
    mano_game_set_screen(game, MANO_SCREEN_SETTINGS);
}

void mano_menu_page_enter_about(mano_game_t *game) {
    mano_game_set_screen(game, MANO_SCREEN_ABOUT);
}

void mano_menu_page_enter_new_game(mano_game_t *game) {
    mano_game_lobby_enter_new(game);
}

void mano_menu_page_enter_join_game(mano_game_t *game) {
    mano_game_lobby_enter_join(game);
}

void mano_menu_page_quit_game(mano_game_t *game) {
    mano_app_stop(mano_game_app(game));
}

void mano_menu_page_enter_character_editor(mano_game_t *game) {
    mano_game_set_screen(game, MANO_SCREEN_CHARACTER_LIST);
}

void mano_menu_page_enter_map_editor(mano_game_t *game) {
    mano_game_set_screen(game, MANO_SCREEN_MAP_LIST);
}

void mano_menu_page_enter_script_editor(mano_game_t *game) {
    mano_script_enter_list(game);
}

void mano_menu_page_enter_recordings(mano_game_t *game) {
    mano_game_set_screen(game, MANO_SCREEN_RECORDING_MANAGER);
}

void mano_menu_page_draw_column(const mano_game_t *game, mano_widget_id_t id,
                                mano_rect_t view,
                                const mano_menu_page_entry_t *rows,
                                size_t row_count) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const float bottom = mano_rect_bottom(view);
    const float natural = column_top(bottom, row_count);
    const float content_height = bottom - natural;
    const float top = fmaxf(0.0F, natural);

    const float offset = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 id, view, content_height);

    const float width = mano_scroll_content_width(view, content_height);
    float row_offset = 0.0F;

    for (size_t index = 0U; index < row_count; ++index) {
        const mano_menu_page_entry_t *entry = &rows[index];

        const mano_rect_t box = {
            .x = view.x,
            .y = top - offset + row_offset,
            .w = width,
            .h = MANO_MENU_BUTTON_HEIGHT,
        };

        row_offset += MANO_MENU_BUTTON_STEP;

        const mano_button_style_t style = {
            .font_size = MANO_MENU_FONT,
            .alpha = 1.0F,
            .face_alpha = MANO_MENU_FACE_ALPHA,
        };

        const char *label =
            mano_locale_tr(mano_locale_instance(), entry->key, entry->key_size);

        if (mano_button_widget_button(
                mano_frame_buttons(frame),
                mano_widget_key(entry->id, entry->id_size), box, label,
                strlen(label), &style)) {
            entry->action(game);
        }
    }

    const mano_scroll_view_t scroll_view = {.content_height = content_height,
                                            .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), id, view,
                                scroll_view, 1.0F);
}

static mano_texture_id_t repository_icon(mano_game_t *game) {
    uint32_t *icon = mano_game_github_icon(game);
    mano_renderer_t *gpu = mano_game_gpu(game);

    if (*icon != MANO_TEXTURE_NONE || gpu == NULL) {
        return *icon;
    }

    mano_image_t *decoded = NULL;

    if (mano_image_decode(mano_ui_github_webp, mano_ui_github_webp_size,
                          &decoded) != MANO_OK ||
        decoded == NULL) {
        return MANO_TEXTURE_NONE;
    }

    mano_image_premultiply_alpha(decoded);

    const mano_pixel_size_t extent = {
        .width = mano_image_width(decoded),
        .height = mano_image_height(decoded),
    };

    *icon = mano_renderer_texture_create_rgba8(gpu, mano_image_pixels(decoded),
                                               extent);

    mano_image_destroy(decoded);
    return *icon;
}

void mano_menu_page_draw_repository_link(const mano_game_t *game,
                                         const char *version,
                                         size_t version_size,
                                         const mano_text_style_t *style) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    const float right =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame)) -
        MANO_MENU_PAGE_COLUMN_MARGIN;

    const float version_top = mano_menu_page_version_top(
        (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame)));

    const float text_width = mano_text_engine_measure(
        mano_surface_painter_text(painter), version, version_size, style);

    const mano_rect_t box = {
        .x = right - text_width - MANO_MENU_ICON_GAP - MANO_MENU_ICON_SIZE,
        .y = version_top +
             ((MANO_MENU_PAGE_VERSION_HEIGHT - MANO_MENU_ICON_SIZE) * 0.5F),
        .w = MANO_MENU_ICON_SIZE,
        .h = MANO_MENU_ICON_SIZE,
    };

    const mano_widget_id_t id = mano_widget_key("menu-github", 11);
    mano_widget_state_t *state = mano_frame_state(frame, id);
    const bool pressed = mano_widget_pressable(frame, id, box, state, true);

    const mano_image_style_t icon_style = {
        .tint = mano_color_scaled_alpha(
            mano_color_mix(mano_color_rgb(0x6F6F7CU, 255U),
                           mano_theme_body_text, state->hover),
            1.0F - (state->press * 0.35F)),
        .radius = mano_uniform_corners(0.0F),
        .cover = false,
    };

    const mano_texture_id_t texture = repository_icon(game);

    if (texture != MANO_TEXTURE_NONE) {
        mano_draw_list_image(mano_surface_painter_draw(painter), texture, box,
                             icon_style, 1.0F);
    }

    if (pressed && !SDL_OpenURL(repository_url)) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logOpenUrlFailed",
                              SDL_GetError());
    }
}
