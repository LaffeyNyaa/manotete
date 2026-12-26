#ifndef MANOTETE_GAME_UI_EDITOR_HOST_TYPES_H
#define MANOTETE_GAME_UI_EDITOR_HOST_TYPES_H

namespace manotete::game::ui {
/// Horizontal extent and vertical offset of the scene editor's form rows.
struct scene_field_geometry {
    float content_w = 0.0F;
    float origin = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_EDITOR_HOST_TYPES_H
