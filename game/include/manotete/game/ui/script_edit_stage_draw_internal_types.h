#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_DRAW_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_DRAW_INTERNAL_TYPES_H

#include <cstddef>
#include <string>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::game::ui::script_edit {
/// One sprite the current line asks the stage to show, resolved to the picture
/// the actor layer draws this frame.
struct stage_draw_target {
    std::string character_id;
    std::size_t slot = 0;
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    int width = 0;
    int height = 0;
    float center = 0.5F;
    bool humanoid = true;
    bool resolved = false;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_DRAW_INTERNAL_TYPES_H
