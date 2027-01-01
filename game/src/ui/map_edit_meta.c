#include "manotete/game/ui/map_edit_meta.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/map_edit_meta_fields.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static float muted_height(mano_frame_t *frame, const mano_map_t *map_data,
                          float width) {
    if (map_data->scenes.count != 0U) {
        return 0.0F;
    }

    const char *hint = TR("mapNoScenes");

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    return mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), hint,
        strlen(hint), &style, width);
}

void mano_map_edit_draw_meta(const mano_game_t *game, const mano_frame_t *frame,
                             const mano_map_state_t *view,
                             const mano_map_editor_state_t *editor,
                             const mano_map_layout_t *layout,
                             mano_map_t *map_data, bool assets_ready) {
    const char *message = editor->message;
    const size_t message_size = strlen(message);
    mano_rect_t area = layout->meta_content;
    area.w += 14.0F;

    float hint_height = muted_height(frame, map_data, area.w);

    mano_map_meta_heights_t heights = mano_map_edit_meta_measure(
        frame, map_data, message, message_size, area, hint_height);

    if (mano_scrolls(layout->meta_scroll, heights.content_height)) {
        area.w = layout->meta_content.w;
        hint_height = muted_height(frame, map_data, area.w);

        heights = mano_map_edit_meta_measure(frame, map_data, message,
                                             message_size, area, hint_height);
    }

    const mano_panel_look_t look = {.face = mano_theme_panel,
                                    .line = mano_theme_border,
                                    .radius = MANO_THEME_PANEL_RADIUS};

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), layout->meta,
                                       look, 1.0F);

    const mano_widget_id_t scroll_id = mano_widget_key("map-meta", 8);

    const float offset =
        mano_scroll_widget_area(mano_frame_scrolling(frame), scroll_id,
                                layout->meta_scroll, heights.content_height);

    const float top = area.y - offset;
    mano_panel_block_t *covered = mano_panel_block_create(frame);

    mano_map_edit_meta_draw_name(game, frame, view, map_data, area, top);

    mano_map_edit_meta_draw_thumb(game, frame, view, map_data, area, top,
                                  assets_ready);

    mano_map_edit_meta_draw_music(frame, editor, area, top);

    mano_map_edit_meta_draw_spawn(game, frame, view, map_data, covered, area,
                                  top, hint_height);

    mano_map_edit_meta_draw_background(game, frame, view, map_data, area, top,
                                       heights.background_top,
                                       heights.background_box_height);

    if (message_size > 0U) {
        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_BODY_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_LEFT,
            0.0F, MANO_FONT_FACE_BODY);

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), message,
            message_size,
            (mano_rect_t){.x = area.x,
                          .y = top + heights.message_top,
                          .w = area.w,
                          .h = heights.message_height},
            &style);
    }

    mano_panel_block_destroy(covered);

    const mano_scroll_view_t scroll_view = {
        .content_height = heights.content_height, .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                layout->meta_scroll, scroll_view, 1.0F);
}
