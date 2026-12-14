#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_DRAW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_DRAW_H

#include <string>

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
struct script_state;

namespace script_edit {
/** Draws the scene image of `path`, asking the GPU for its size again only when
    the image changes. A null or empty path clears the cached image. */
void draw_stage_background(core::state &game, engine::ui::frame_state &frame,
                           script_state &state, const std::string *path);

/** Draws the sprites the shown line asks for and animates them like the played
    stage; a null line fades every sprite out. */
void draw_stage_sprites(core::state &game, engine::ui::frame_state &frame,
                        script_state &state, const data::script_line *line,
                        float opacity);
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_DRAW_H
