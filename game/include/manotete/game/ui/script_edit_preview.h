#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_H

#include <cstddef>
#include <optional>
#include <string_view>

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct map;
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;

namespace script_edit {
/// Which script position a stage cross-fade starts from. A struct so the scene
/// and line indices cannot trade places at the call site.
struct stage_fade_from {
    std::optional<std::size_t> scene;
    std::optional<std::size_t> line;
};

struct script_edit_preview_helpers {
    /// Cross-fades the stage to the next scene while keeping the old frame.
    static void start_stage_fade(script_state &state,
                                 const stage_fade_from &from,
                                 std::string_view background);
};
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_H
