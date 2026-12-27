#ifndef MANOTETE_GAME_UI_MAP_EDIT_PAGE_H
#define MANOTETE_GAME_UI_MAP_EDIT_PAGE_H

#include <cstddef>
#include <optional>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

/// The map editor page: the canvas asset fade, the modal latch and escape
/// order, the header, and the gestures that zoom, pan and open the context
/// menu on the scene under the pointer.
struct map_edit_page {
    /// The two overlay boxes the canvas draws above the map itself.
    struct canvas_boxes {
        rect floor;
        rect coordinates;
    };

    /// Whether the pointer is over the canvas at all, and whether it is over
    /// the map itself rather than over a dropdown or the zoom readout.
    struct canvas_hover {
        bool area = false;
        bool pointing = false;
    };

    /// The pointer in map layout coordinates, reported together with the zoom
    /// ratio the camera and the scene cards are placed with.
    struct canvas_pointer {
        float x;
        float y;
        float ratio;
    };

    /// Whether the map's art is in VRAM; the fade waits for it so the canvas
    /// does not pop in after the transition.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @return True when the assets are ready; false otherwise.
    static bool sync_canvas_assets(core::game &game, frame &frame,
                                   map_state &view);

    /// Drops the scene cards, the open dropdowns and any music audition of the
    /// map the editor left, so a newly opened map does not inherit them.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    static void sync_editor_state(core::game &game, frame &frame,
                                  core::map_editor_state &editor,
                                  map_state &view, data::map &map_data);

    /// Advances the four modal fades and reports whether one of them blocks the
    /// editor underneath.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @return True when a modal blocks the editor; false otherwise.
    static bool advance_modals(core::game &game, frame &frame,
                               core::map_editor_state &editor, map_state &view);

    /// Escape closes the topmost layer, and the last layer leaves the screen.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void handle_escape(core::game &game, frame &frame,
                              core::map_editor_state &editor, map_state &view);

    /// Draws the page header and its export button.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    static void draw_header(core::game &game, frame &frame,
                            core::map_editor_state &editor, map_state &view,
                            data::map &map_data);

    /// Holds the canvas still while a modal is up: the guard blocks its input
    /// for as long as it lives, and the dropdowns and the context menu close
    /// with it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @param guard Borrowed std::optional<input_block> supplied by the caller.
    /// @param blocking True to enable blocking; false to leave it off.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void hold_canvas(core::game &game, frame &frame,
                            core::map_editor_state &editor, map_state &view,
                            std::optional<input_block> &guard, bool blocking);

    /// Clicking a scene card opens the scene editor on it and closes whatever
    /// the canvas had open.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param editor Editor state owning the current selection.
    /// @param pointing True to enable pointing; false to leave it off.
    /// @param hovered Borrowed std::optional<std::size_t> supplied by the
    /// caller.
    static void open_scene_at(core::game &game, frame &frame, map_state &view,
                              core::map_editor_state &editor, bool pointing,
                              std::optional<std::size_t> hovered);

    /// Where the pointer is relative to the canvas and to the map itself.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param boxes The two overlay boxes of the canvas.
    /// @param assets_ready True to enable assets ready; false to leave it off.
    /// @return Which regions the pointer is over this frame.
    static canvas_hover canvas_target(frame &frame, const map_layout &layout,
                                      const canvas_boxes &boxes,
                                      bool assets_ready);

    /// A pinch or the wheel zooms around its anchor, and the pan follows the
    /// anchor so the point under the fingers stays put while the zoom eases in.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param hover True while the pointer is over the widget.
    static void apply_zoom(frame &frame, core::map_editor_state &editor,
                           const map_layout &layout, const canvas_hover &hover);

    /// The middle button holds a pan while it stays down, and one finger pans
    /// the map under itself.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param hover True while the pointer is over the widget.
    static void apply_pan(frame &frame, core::map_editor_state &editor,
                          const canvas_hover &hover);

    /// Right-clicking the canvas opens the context menu on the scene under the
    /// pointer, storing both the menu's offset and the world position it maps
    /// to.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view Read-only view state consulted for this frame.
    /// @param editor Editor state owning the current selection.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param unit Text fragment repeated to build the test input.
    /// @param layout_mouse Read-only engine::ui::point borrowed for the call.
    /// @param hover True while the pointer is over the widget.
    static void open_scene_menu(frame &frame, const map_state &view,
                                core::map_editor_state &editor,
                                const map_layout &layout, float unit,
                                const engine::ui::point &layout_mouse,
                                const canvas_hover &hover);

    /// The canvas gestures: a pinch or the wheel zooms around its anchor, the
    /// middle button and one finger pan, and the right button opens the
    /// context menu on the scene under the pointer.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view Read-only view state consulted for this frame.
    /// @param editor Editor state owning the current selection.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param unit Text fragment repeated to build the test input.
    /// @param hover True while the pointer is over the widget.
    /// @return The pointer in map layout coordinates with its zoom ratio.
    static canvas_pointer
    apply_canvas_input(frame &frame, const map_state &view,
                       core::map_editor_state &editor, const map_layout &layout,
                       float unit, const canvas_hover &hover);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_PAGE_H
