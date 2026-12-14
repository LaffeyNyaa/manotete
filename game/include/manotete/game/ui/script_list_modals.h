#ifndef MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_H
#define MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_H

namespace manotete::game::core {
struct state;
}

namespace manotete::engine::ui {
struct frame_state;
}

namespace manotete::game::ui {
struct script_state;

namespace script_list {
void request_create(script_state &state);

/** Draws the add dialog; `interactive` stays false until it finished fading
    in, so no input reaches it before or during the fade. */
void draw_create(core::state &game, engine::ui::frame_state &frame,
                 script_state &state, float opacity, bool interactive);

void draw_delete(core::state &game, engine::ui::frame_state &frame,
                 script_state &state, bool interactive);

void request_rename(core::state &game, script_state &state);

void draw_rename(core::state &game, engine::ui::frame_state &frame,
                 script_state &state, float opacity, bool interactive);
} // namespace script_list
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_H
