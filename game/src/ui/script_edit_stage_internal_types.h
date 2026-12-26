#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_INTERNAL_TYPES_H

#include <cstddef>
#include <string>

namespace manotete::game::data {
struct script_line;
}

namespace manotete::game::ui::script_edit {
/// Where a flat preview index lands in the script; a struct so the two out
/// indices cannot be handed to each other's place.
struct flat_place {
    std::size_t scene = 0;
    std::size_t line = 0;
};

/// What the stage should show this frame: the scene, line and map image.
struct stage_target {
    std::size_t scene = 0;
    std::size_t line_index = 0;
    const data::script_line *line = nullptr;
    const std::string *image = nullptr;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_INTERNAL_TYPES_H
