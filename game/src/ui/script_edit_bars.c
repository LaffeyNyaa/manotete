#include <string.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_bar_controls.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_EDIT_BAR_PANEL_ALPHA 0xE8

void mano_script_editor_host_draw_top_bar(const mano_script_editor_host_t *host,
                                          const mano_frame_t *frame,
                                          const mano_script_state_t *state,
                                          float alpha) {
    const mano_game_t *game = mano_script_editor_host_owner(host);
    const mano_rect_t bar = mano_script_edit_editor_top_bar(frame);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill(
        draw, bar,
        mano_color_scaled_alpha(
            mano_color_with_alpha(mano_theme_panel,
                                  MANO_SCRIPT_EDIT_BAR_PANEL_ALPHA),
            alpha));

    const mano_rect_t divider = {
        bar.x,
        mano_rect_bottom(bar) - 1.0F,
        bar.w,
        1.0F,
    };

    mano_draw_list_fill(draw, divider,
                        mano_color_scaled_alpha(mano_theme_border, alpha));

    float right_edge = 0.0F;

    mano_script_bar_controls_draw_back_and_title((mano_game_t *)game, frame,
                                                 alpha, &right_edge);

    const char *saved = mano_script_tr("scriptSaved");
    const size_t saved_size = strlen(saved);

    mano_text_style_t saved_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const float saved_width = mano_text_engine_measure(
        mano_surface_painter_text(mano_frame_surfaces(frame)), saved,
        saved_size, &saved_style);

    const mano_script_top_bar_geometry_t geometry = {
        right_edge,
        saved_width,
        bar.w,
    };

    const mano_script_top_bar_layout_t layout =
        mano_script_bar_controls_measure_top_bar(frame, (mano_game_t *)game,
                                                 state, geometry);

    mano_script_bar_controls_draw_top_buttons((mano_game_t *)game, frame, alpha,
                                              &layout);

    saved_style.tint = mano_color_scaled_alpha(
        mano_theme_secondary, alpha * mano_script_state_saved(state)->current);

    const mano_rect_t saved_box = {
        layout.saved_left,
        14.0F,
        layout.saved_width,
        MANO_ROW_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), saved_box, saved,
                                   saved_size, &saved_style);
}

void mano_script_editor_host_draw_bars(const mano_script_editor_host_t *host,
                                       const mano_frame_t *frame,
                                       const mano_script_state_t *state,
                                       float alpha) {
    const mano_game_t *game = mano_script_editor_host_owner(host);
    const mano_rect_t bar = mano_script_edit_editor_bars(frame);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill(
        draw, bar,
        mano_color_scaled_alpha(
            mano_color_with_alpha(mano_theme_panel,
                                  MANO_SCRIPT_EDIT_BAR_PANEL_ALPHA),
            alpha));

    const mano_rect_t divider = {
        bar.x,
        mano_rect_bottom(bar) - 1.0F,
        bar.w,
        1.0F,
    };

    mano_draw_list_fill(draw, divider,
                        mano_color_scaled_alpha(mano_theme_border, alpha));

    mano_script_bar_controls_draw_bar_row((mano_game_t *)game, frame, state,
                                          alpha, bar.y + 8.0F, true);

    mano_script_bar_controls_draw_bar_row((mano_game_t *)game, frame, state,
                                          alpha, bar.y + 56.0F, false);
}
