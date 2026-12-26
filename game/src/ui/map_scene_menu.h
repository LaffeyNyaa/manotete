#ifndef MANOTETE_GAME_UI_MAP_SCENE_MENU_H
#define MANOTETE_GAME_UI_MAP_SCENE_MENU_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

/// The canvas context menu of the map editor: its own item button and the two
/// actions it offers on the scene under the pointer.
struct map_scene_menu {
    /// Draws one menu row and reports whether it was clicked.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param area Screen rectangle in logical pixels.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @return True when the row was clicked; false otherwise.
    static bool item(frame &frame, widget_id id, const rect &area,
                     std::string_view text, float opacity);

    /// Appends a scene at the spot the menu was opened on, adopting it as the
    /// spawn while the map still has none.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param target Destination selected by the current layout or request.
    /// @param editor Editor state owning the current selection.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void add_scene(core::game &game, data::map &target,
                          core::map_editor_state &editor);

    /// Hands the scene deletion over to the shared confirmation dialog.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param editor Editor state owning the current selection.
    static void open_scene_delete(core::game &game,
                                  core::map_editor_state &editor);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_MAP_SCENE_MENU_H
