#include <cstddef>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using detail::scene_edit_page;
using engine::i18n::tr;
using engine::ui::frame;
using engine::ui::rect;

void ui::editor_host::prepare_scene_edit(core::game &game, frame &frame,
                                         scene_state &view,
                                         core::map_editor_state &editor,
                                         bool &blocking) {
    scene_edit_page::sync_scene_switch(game, frame, view, editor,
                                       *game.current_scene());

    view.preview_fade.sync(view.preview_ready);
    screen_helpers::advance_fade(frame, view.preview_fade);

    view.adjacent_modal.sync(editor.adjacent_add_open);
    screen_helpers::advance_fade(frame, view.adjacent_modal);

    blocking = editor.adjacent_add_open || view.adjacent_modal.visible();
}

void ui::editor_host::handle_scene_edit_navigation(
    core::game &game, frame &frame, scene_state &view,
    core::map_editor_state &editor, bool blocking) {
    scene_edit_page::handle_scene_escape(game, frame, editor, view, blocking);

    if (blocking) {
        view.adjacent = {};
    }

    if (screen_helpers::page_header(frame, tr(engine::i18n::key::sceneEdit))) {
        view.adjacent = {};
        view.music_open = false;
        editor.adjacent_add_open = false;
        editor.adjacent_add_index = 0;
        game.screens().set_screen(core::screen::MapEdit);
    }
}

void ui::editor_host::draw_scene_edit_fields(
    core::game &game, frame &frame, scene_state &view, data::map &map_data,
    data::scene &item, const scene_field_geometry &geometry) {
    const float content_w = geometry.content_w;
    const float origin = geometry.origin;

    const scene_edit_layout::panel_boxes layout =
        scene_edit_layout::measure_panel(frame);

    const scene_edit_layout::form_rows rows = scene_edit_layout::measure_rows();

    const rect area{
        .x = layout.content_x,
        .y = 0.0F,
        .w = content_w,
        .h = 0.0F,
    };

    scene_edit_page::draw_name_row(game, frame, view, item, map_data, area,
                                   origin + rows.name);

    scene_edit_page::draw_image_section(game, frame, view, item, area, layout,
                                        origin, rows, content_w);

    scene_edit_page::draw_position_rows(game, frame, view, item, map_data, area,
                                        origin, rows);

    {
        panel_block covered(frame);

        scene_edit_page::draw_music_row(game, frame, view, map_data, item, area,
                                        origin + rows.music, covered);

        form_helpers::section_title(frame, area, origin + rows.reverb_section,
                                    tr(engine::i18n::key::sceneSoundReverb));

        scene_edit_page::draw_echo_row(game, frame, map_data, item, area,
                                       origin + rows.echo);

        game.editors_ui().draw_adjacent_panel(frame, view, map_data, item, area,
                                              origin + rows.adjacent_section);
    }
}
} // namespace manotete::game::ui
