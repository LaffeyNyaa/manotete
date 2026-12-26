#ifndef MANOTETE_GAME_UI_SCENE_ADJACENT_PANEL_H
#define MANOTETE_GAME_UI_SCENE_ADJACENT_PANEL_H

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/scene_edit_adjacent_internal_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The adjacent-scene list of the scene editor: the add button and its dialog,
/// the draggable rows that remove one neighbour, and the commit that writes the
/// reordered list back.
struct scene_adjacent_panel {
    /// Adds the scene the dialog picked to the list and closes the dialog.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void confirm_adjacent_dialog(core::game &game, scene_state &view);

    /// Writes the reordered list back, drops a neighbour the row button removed
    /// and stores the map once.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param removed_index Zero-based index that the row asked to remove.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    commit_adjacent_changes(core::game &game, frame &frame, scene_state &view,
                            data::map &map_data, const data::scene &item,
                            std::optional<std::size_t> removed_index);

    /// Draws the row's name face and its delete button.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param name_box Rectangle the scene name occupies.
    /// @param name Borrowed UTF-8 text; must outlive the call.
    /// @param remove_box Rectangle the delete button occupies.
    /// @param face Read-only adjacent_face borrowed for the call.
    static void draw_adjacent_faces(frame &frame, const rect &name_box,
                                    std::string_view name,
                                    const rect &remove_box,
                                    const adjacent_face &face);

    /// Draws one adjacency row and reports what the pointer did on it.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param row_box Rectangle the row occupies.
    /// @param name Borrowed UTF-8 text; must outlive the call.
    /// @param index Zero-based index into the surrounding list.
    /// @param widths Read-only adjacent_row_widths borrowed for the call.
    /// @return What the row reported this frame.
    static adjacent_row_result
    draw_adjacent_row(frame &frame, const rect &row_box, std::string_view name,
                      std::size_t index, const adjacent_row_widths &widths);

    /// The height the empty-list hint needs at `width`.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param width Width in logical pixels.
    /// @return The measured height in logical pixels.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static float empty_rows_height(frame &frame, float width);

    /// Follows the dragged row into whichever slot the pointer is over.
    /// @param view View state read and updated for this frame.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param cells Slot rectangles in logical pixels.
    static void hover_drag_slot(scene_state &view, const frame &frame,
                                const std::vector<rect> &cells);

    /// Measures the header row, the add button and the row extents of the
    /// panel below `top`.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @return The measured panel boxes.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static adjacent_panel_layout measure_panel(frame &frame, const rect &area,
                                               float top);

    /// The add button and the button that opens its dialog.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param layout The measured panel boxes of this frame.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_add_controls(frame &frame, core::map_editor_state &editor,
                                  scene_state &view, const data::map &map_data,
                                  const adjacent_panel_layout &layout);

    /// The scrolling neighbour rows, reporting the row whose delete button was
    /// pressed.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param area Screen rectangle in logical pixels.
    /// @param layout The measured panel boxes of this frame.
    /// @return Zero-based index that the row asked to remove, if any.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static std::optional<std::size_t>
    draw_rows(frame &frame, scene_state &view, const data::map &map_data,
              const data::scene &item, const rect &area,
              const adjacent_panel_layout &layout);

    /// The hint that shows while the scene has no neighbours.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param area Screen rectangle in logical pixels.
    /// @param rows_top Scalar value in rows top, in the units of the
    /// surrounding layout.
    static void draw_empty(frame &frame, const rect &area, float rows_top);

    /// The row being dragged, drawn last so it floats above the remaining rows.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param area Screen rectangle in logical pixels.
    /// @param layout The measured panel boxes of this frame.
    static void draw_held_row(frame &frame, scene_state &view,
                              const data::map &map_data,
                              const data::scene &item, const rect &area,
                              const adjacent_panel_layout &layout);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCENE_ADJACENT_PANEL_H
