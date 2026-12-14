#ifndef MANOTETE_GAME_UI_SCRIPT_MODAL_H
#define MANOTETE_GAME_UI_SCRIPT_MODAL_H

namespace manotete::game::core {
struct state;
}

namespace manotete::engine::ui {
struct frame_state;
}

namespace manotete::game::ui {
struct script_state;

/** Closes the topmost confirmation, if one is open; reports whether it closed
    one so an Escape handler knows the press was handled. */
bool close_script_dialogs(script_state &state);

/** The scene and dialogue delete confirmation, shared by the list and the
    editor so both keep the same fade, Escape and clamping behavior. */
void draw_script_delete(core::state &game, engine::ui::frame_state &frame,
                        bool interactive);

/** The editor's result message dialog, shared by both screens because an export
    started on the list lands back on either one. */
void draw_script_message(core::state &game, engine::ui::frame_state &frame,
                         bool interactive);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_MODAL_H
