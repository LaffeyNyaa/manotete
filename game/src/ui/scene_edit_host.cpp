#include <memory>
#include <optional>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/scene_edit_layout.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
void ui::editor_host::draw_scene_edit() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    core::map_editor_state &editor = game.map_editor();
    data::map *map_data = game.current_map();
    data::scene *item = game.current_scene();

    if (map_data == nullptr || item == nullptr) {
        frame.surfaces().draw().fill(frame.metrics().viewport(),
                                     engine::ui::theme::backdrop);

        game.screens().set_screen(core::screen::MapEdit);
        return;
    }

    if (game.scene_view() == nullptr) {
        game.scene_view_slot() = std::make_unique<scene_state>();
    }

    scene_state &view = *game.scene_view();

    const scene_edit_layout::panel_boxes layout =
        scene_edit_layout::measure_panel(frame);

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    bool blocking = false;
    prepare_scene_edit(game, frame, view, editor, blocking);

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    handle_scene_edit_navigation(game, frame, view, editor, blocking);

    frame.surfaces().panel_surface(
        layout.panel,
        {.face = engine::ui::theme::panel, .line = engine::ui::theme::border});

    std::optional<input_block> outside;

    if (!layout.panel.contains(frame.pointer().mouse())) {
        outside.emplace(frame);
    }

    const scene_edit_layout::form_rows rows = scene_edit_layout::measure_rows();
    const float content_full = layout.content_w;

    const float initial_height =
        rows.adjacent_section +
        scene_edit_adjacent_helpers::adjacent_panel_height(frame, *item,
                                                           content_full) +
        (scene_edit_layout::panel_padding * 2.0F);

    // The rows clear the scrollbar gutter only while the bar actually exists,
    // so a list that fits keeps its full width instead of a dead right band.
    const float gutter = engine::ui::widget_detail::scroll_gutter_for(
        layout.scroll, initial_height);

    const float content_w = content_full - gutter;

    const float content_height =
        rows.adjacent_section +
        scene_edit_adjacent_helpers::adjacent_panel_height(frame, *item,
                                                           content_w) +
        (scene_edit_layout::panel_padding * 2.0F);

    if (view.adjacent.dragging && view.adjacent.touch_drag) {
        frame.pointer().clear_pan();
    }

    const float offset = frame.scrolling().scroll_area(
        widget_key("scene-scroll"), layout.scroll, content_height);

    draw_scene_edit_fields(
        game, frame, view, *map_data, *item,
        {.content_w = content_w, .origin = layout.content_top - offset});

    frame.scrolling().scroll_area_end(
        widget_key("scene-scroll"), layout.scroll,
        {.content_height = content_height, .offset = offset});

    outside.reset();
    guard.reset();

    if (view.adjacent_modal.visible()) {
        game.editors_ui().draw_adjacent_modal(frame, view);
    }
}
} // namespace manotete::game::ui
