#ifndef MANOTETE_GAME_UI_RECORDING_DETAILS_VIEW_H
#define MANOTETE_GAME_UI_RECORDING_DETAILS_VIEW_H

#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The recording manager's details panel: the thumbnail the shown recording
/// owns and the scrolling block of facts printed under it.
struct recording_details_view {
    /// The recorded picture, drawn only once the asset cache settled it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param path Game-form path using forward slashes.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_thumbnail(core::game &game, frame &frame, const rect &box,
                               const std::string &path, float opacity);

    /// The scrolling block of facts about one recording.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param area Screen rectangle in logical pixels.
    /// @param entry Single element of the caller's collection, read only.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_details(frame &frame, const rect &area,
                             const recording::recording_info &entry,
                             float opacity);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_RECORDING_DETAILS_VIEW_H
