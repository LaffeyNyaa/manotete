#pragma once

namespace manotete::engine::ui {
struct frame_state;
}

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
struct script_state;
}

namespace manotete::game::ui::script_edit {

/** Draws the voice panel of the script editor's right column: the two online
    API rows and the generation actions, faded by `alpha` with the chrome. */
void draw_right_column(core::state &game, engine::ui::frame_state &frame,
                       script_state &state, float alpha);

} // namespace manotete::game::ui::script_edit
