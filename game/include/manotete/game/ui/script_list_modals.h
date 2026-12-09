#pragma once

namespace manotete::game::core {
struct state;
}

namespace manotete::engine::ui {
struct frame_state;
}

namespace manotete::game::ui {

struct script_state;

namespace script_list {

/** Opens the add dialog with a cleared name, map choice and error line. */
void request_create(script_state &state);

/** Draws the add dialog; `interactive` stays false until it finished fading
    in, so no input reaches it before or during the fade. */
void draw_create(core::state &game, engine::ui::frame_state &frame,
                 script_state &state, float opacity, bool interactive);

/** Draws the script delete confirmation and applies the deletion. */
void draw_delete(core::state &game, engine::ui::frame_state &frame,
                 script_state &state, bool interactive);

/** Opens the rename dialog filled with the selected script's name. */
void request_rename(core::state &game, script_state &state);

/** Draws the rename dialog; `interactive` gates it like `draw_create`. */
void draw_rename(core::state &game, engine::ui::frame_state &frame,
                 script_state &state, float opacity, bool interactive);

} // namespace script_list

} // namespace manotete::game::ui
