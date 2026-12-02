#pragma once

namespace mano::game::core {
struct state;
}

namespace mano::game::data {
struct script_line;
}

namespace mano::engine::ui {
struct frame_state;
}

namespace mano::game::ui {

struct typewriter;

namespace script_edit {

/** A null `typer` shows the whole text, as the idle editor needs. */
void draw_script_dialogue(core::state &game, engine::ui::frame_state &frame,
                          const data::script_line *line,
                          const typewriter *typer);

} // namespace script_edit
} // namespace mano::game::ui
