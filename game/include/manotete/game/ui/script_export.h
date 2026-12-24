#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_H

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::script_export {
/// Whether the dialog is visible or still fading, so the editor keeps blocking
/// input underneath it until the fade finishes.
bool settings_open(const core::game &game);
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_H
