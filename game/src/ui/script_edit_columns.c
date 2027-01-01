#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_props_column.h"

void mano_script_editor_host_draw_left_column(
    const mano_script_editor_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, float alpha) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    const mano_rect_t panel = mano_script_edit_editor_left_column(frame);

    const mano_panel_look_t look = {
        mano_color_with_alpha(mano_theme_panel, 0xF0),
        mano_theme_border,
        MANO_THEME_PANEL_RADIUS,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), panel, look,
                                       alpha);

    const mano_rect_t view = mano_rect_inset_uniform(panel, MANO_THEME_STROKE);
    const float reserved = mano_script_edit_add_actor_band_height();

    const mano_rect_t scroll_view = {
        view.x,
        view.y,
        view.w,
        view.h > reserved ? view.h - reserved : 0.0F,
    };

    const float height = MANO_SCRIPT_EDIT_PANEL_PADDING_Y +
                         mano_script_props_column_left_content_height(game);

    const float inner_width = mano_scroll_content_width(scroll_view, height) -
                              (MANO_SCRIPT_EDIT_PANEL_PADDING_X * 2.0F);

    const mano_rect_t content = {
        scroll_view.x + MANO_SCRIPT_EDIT_PANEL_PADDING_X,
        scroll_view.y + MANO_SCRIPT_EDIT_PANEL_PADDING_Y,
        inner_width > 0.0F ? inner_width : 0.0F,
        0.0F,
    };

    const mano_widget_id_t scroll_id =
        mano_widget_key(MANO_SCRIPT_EDIT_LEFT_SCROLL_NAME,
                        sizeof(MANO_SCRIPT_EDIT_LEFT_SCROLL_NAME) - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, scroll_view, height);

    float y = scroll_view.y + MANO_SCRIPT_EDIT_PANEL_PADDING_Y - offset +
              MANO_SCRIPT_PROPS_MARGIN_TOP;

    mano_script_props_column_draw_props(game, frame, scroll_view, state, alpha,
                                        content, &y);

    mano_script_editor_host_draw_actors(host, frame, scroll_view, state, alpha,
                                        content, &y);

    const mano_scroll_view_t scroll = {height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                scroll_view, scroll, alpha);

    const mano_script_edit_add_actor_place_t place = {
        content.x,
        content.w,
        mano_rect_bottom(view),
    };

    mano_script_editor_host_draw_add_actor(host, frame, state, alpha, place);
}
