#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_DIALOGUE_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_DIALOGUE_H

#include <string_view>

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct script_line;
}

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui {
struct typewriter;

namespace script_edit {
/// The scroll region of the editor's dialogue box. The stage resets it when the
/// shown line changes and the dialogue draws it, so the id lives in this header
/// rather than in two string literals that can drift apart.
inline constexpr std::string_view dialogue_scroll_name =
    "script-dialogue-scroll";
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_DIALOGUE_H
