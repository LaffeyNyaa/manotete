#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_DIALOGUE_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_DIALOGUE_H

#include <string_view>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::data {
struct script_line;
}

namespace manotete::engine::ui {
struct frame_state;
}

namespace manotete::game::ui {
struct typewriter;

namespace script_edit {
/** The scroll region of the editor's dialogue box. The stage resets it when the
    shown line changes and the dialogue draws it, so the id lives in this header
    rather than in two string literals that can drift apart. */
inline constexpr std::string_view dialogue_scroll_name =
    "script-dialogue-scroll";

/** A null `typer` shows the whole text, as the idle editor needs. */
void draw_script_dialogue(core::state &game, engine::ui::frame_state &frame,
                          const data::script_line *line,
                          const typewriter *typer);
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_DIALOGUE_H
