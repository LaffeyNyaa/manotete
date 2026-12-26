#ifndef MANOTETE_GAME_UI_PRESET_NAME_LIST_H
#define MANOTETE_GAME_UI_PRESET_NAME_LIST_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The left name column of the presets modal: the add and delete buttons that
/// flank it and the rows it scrolls through.
struct preset_name_list {
    /// The add and delete buttons that flank the name list; returns the box the
    /// delete button took, since the list frame ends one gap above it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param entry Single element of the caller's collection, read only.
    /// @param view View state read and updated for this frame.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param body_bottom Lower bound of the text area in logical pixels.
    /// @param ready True when the action is enabled and acknowledged.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @return The box the delete button took.
    static rect draw_buttons(core::game &game, frame &frame,
                             data::character &entry, character_state &view,
                             const rect &content, float body_bottom, bool ready,
                             float alpha);

    /// Draws one name row and reports whether it was pressed.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param row Row rectangle in logical pixels.
    /// @param index Zero-based index into the surrounding list.
    /// @param name Borrowed display or entity name; caller keeps ownership.
    /// @param selected True when the row or option currently has selection.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    /// @return True when the row was pressed; false otherwise.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static bool draw_row(frame &frame, const rect &row, std::size_t index,
                         std::string_view name, bool selected, float alpha,
                         bool ready);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PRESET_NAME_LIST_H
