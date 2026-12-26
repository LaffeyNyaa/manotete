#ifndef MANOTETE_GAME_UI_MAP_CANVAS_DRAW_H
#define MANOTETE_GAME_UI_MAP_CANVAS_DRAW_H

#include <cstdint>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;

/// What the canvas paints between its panel edges: the scene cards on the shown
/// storey, the links routed between them and the yaw chip on every card.
struct map_canvas_draw {
    /// Folds what the metadata panel shows, so the canvas compares a hash
    /// instead of concatenating a fresh signature string every frame.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @return Computed count or index.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static std::uint64_t meta_source_hash(core::game &game,
                                          const data::map &map_data);

    /// Marks the off-storey scenes that keep a card on the shown storey, so
    /// their floor can be read instead of vanishing from the canvas.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param floor_y Scalar value in floor y, in the units of the surrounding
    /// layout.
    /// @param ghosts Borrowed std::vector<bool> supplied by the caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void mark_ghosts(const data::map &map_data, float floor_y,
                            std::vector<bool> &ghosts);

    /// A solid triangle in `box`, pointing along `step` (0 up, 1 right, 2 down,
    /// 3 left). The font has no rotated triangle, so it is drawn row by row.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param step Count or index used by step.
    /// @param tint Read-only color borrowed for the call.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_arrow(frame &frame, const rect &box, int step,
                           const color &tint);

    /// Eases every drawn link toward the routes the current layout produced and
    /// drops the ones nothing routes through any more.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param segments Read-only std::vector<link_segment> borrowed for the
    /// call.
    static void sync_lines(frame &frame, map_state &view,
                           const std::vector<link_segment> &segments);

    /// Paints the routed links in canvas coordinates.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view Read-only view state consulted for this frame.
    /// @param camera Canvas camera placing the card in screen space.
    static void draw_links(frame &frame, const map_state &view,
                           const canvas_camera &camera);

    /// Paints one scene card, its label bar and its yaw chip.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param item Single element of the caller's collection, read only.
    /// @param place Scene card whose opacity and box are derived.
    /// @param camera Canvas camera placing the card in screen space.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param interaction Read-only engine::ui::widget_state borrowed for the
    /// call.
    static void draw_scene_card(core::game &game, frame &frame,
                                const data::scene &item, const link_card &place,
                                const canvas_camera &camera, float opacity,
                                const engine::ui::widget_state &interaction);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_MAP_CANVAS_DRAW_H
