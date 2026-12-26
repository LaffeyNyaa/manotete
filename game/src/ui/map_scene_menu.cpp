#include "manotete/game/ui/map_scene_menu.h"

#include <string>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/editor/editor.h"

namespace manotete::game::ui::detail {
bool map_scene_menu::item(frame &frame, widget_id id, const rect &area,
                          std::string_view text, float opacity) {
    engine::ui::button_style style;
    style.alpha = opacity;
    return frame.buttons().button(id, area, text, style);
}

void map_scene_menu::add_scene(core::game &game, data::map &target,
                               core::map_editor_state &editor) {
    const int index = target.scene_add(
        std::string{engine::i18n::tr(engine::i18n::key::sceneNew)},
        {
            .position =
                {
                    editor.context_world_x,
                    editor.floor_y.value_or(0.0F),
                    editor.context_world_z,
                },
            .yaw = 0.0F,
        });

    if (index >= 0) {
        std::ignore = game.data()->map_save(target);

        if (!target.spawn_scene.has_value()) {
            target.spawn_scene = index;
            std::ignore = game.data()->map_save(target);
        }
    }

    editor.context_menu_open = false;
}

void map_scene_menu::open_scene_delete(core::game &game,
                                       core::map_editor_state &editor) {
    if (!editor.context_scene_index) {
        return;
    }

    game.delete_confirm_open() = true;
    game.delete_type() = core::delete_kind::Scene;

    game.delete_index() = static_cast<std::size_t>(*editor.context_scene_index);

    editor.context_menu_open = false;
}
} // namespace manotete::game::ui::detail
