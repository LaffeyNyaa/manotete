#include "manotete/game/ui/scene_edit.h"

#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/scene_edit_layout.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_scene_edit_prepare(const mano_game_t *game, const mano_frame_t *frame,
                             const mano_scene_state_t *view,
                             const mano_map_editor_state_t *editor,
                             bool *blocking) {
    mano_scene_t *item = mano_game_current_scene(game);

    if (item != NULL) {
        mano_scene_edit_page_sync_scene_switch(game, frame, view, editor, item);
    }

    mano_fade_sync(&view->preview_fade, view->preview_ready);
    mano_screen_advance_fade(frame, &view->preview_fade);

    mano_fade_sync(&view->adjacent_modal, editor->adjacent_add_open);
    mano_screen_advance_fade(frame, &view->adjacent_modal);

    *blocking =
        editor->adjacent_add_open || mano_fade_visible(&view->adjacent_modal);
}

void mano_scene_edit_navigation(const mano_game_t *game,
                                const mano_frame_t *frame,
                                mano_scene_state_t *view,
                                mano_map_editor_state_t *editor,
                                bool blocking) {
    mano_scene_edit_page_handle_scene_escape(game, frame, editor, view,
                                             blocking);

    if (blocking) {
        memset(&view->adjacent, 0, sizeof(view->adjacent));
    }

    const char *title = TR("sceneEdit");

    if (mano_screen_page_header(frame, title, strlen(title), true, 1.0F)) {
        memset(&view->adjacent, 0, sizeof(view->adjacent));
        view->music_dropdown.open = false;
        editor->adjacent_add_open = false;
        editor->adjacent_add_index = 0;
        mano_game_set_screen(game, MANO_SCREEN_MAP_EDIT);
    }
}

void mano_scene_edit_draw_fields(const mano_game_t *game,
                                 const mano_frame_t *frame,
                                 const mano_scene_state_t *view,
                                 const mano_map_t *map_data, mano_scene_t *item,
                                 const mano_scene_field_geometry_t *geometry,
                                 const mano_panel_block_t *covered) {
    const mano_scene_edit_panel_boxes_t layout =
        mano_scene_edit_layout_measure_panel(frame);

    const mano_scene_edit_form_rows_t rows =
        mano_scene_edit_layout_measure_rows();

    const mano_rect_t area = {
        .x = layout.content_x, .y = 0.0F, .w = geometry->content_w, .h = 0.0F};

    const float origin = geometry->origin;

    mano_scene_edit_page_draw_name_row(game, frame, view, item, map_data, area,
                                       origin + rows.name);

    mano_scene_edit_page_draw_image_section(game, frame, view, item, area,
                                            &layout, origin, &rows,
                                            geometry->content_w);

    mano_scene_edit_page_draw_position_rows(game, frame, view, item, map_data,
                                            area, origin, &rows);

    mano_scene_edit_page_draw_music_row(game, frame, view, map_data, item, area,
                                        origin + rows.music, covered);

    const char *reverb = TR("sceneSoundReverb");

    mano_form_section_title(frame, area, origin + rows.reverb_section, reverb,
                            strlen(reverb));

    mano_scene_edit_page_draw_echo_row(game, frame, map_data, item, area,
                                       origin + rows.echo);

    mano_scene_edit_draw_adjacent_panel(game, frame, view, map_data, item, area,
                                        origin + rows.adjacent_section);
}
