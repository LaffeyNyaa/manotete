#ifndef MANOTETE_GAME_UI_PLAY_SNAPSHOT_PAINTER_H
#define MANOTETE_GAME_UI_PLAY_SNAPSHOT_PAINTER_H

#include "manotete/engine/ui/frame.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
struct play_stage_snapshot;
struct sprite_paint;
struct stage_image;
} // namespace manotete::game::ui

namespace manotete::game::ui {
using engine::ui::frame;

/// Paints a frozen stage snapshot — its fill, background and sprites — exactly
/// the way the live stage draws them, so a scene fade's outgoing frame and a
/// script line look like the stage they replace.
class play_snapshot_painter {
  public:
    /// Paints one snapshot.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param snapshot Snapshot to paint.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw(core::game &game, frame &frame,
                     const play_stage_snapshot &snapshot, float opacity);

  private:
    static void draw_sprite(frame &frame, const stage_image &image,
                            const sprite_paint &paint, bool humanoid);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SNAPSHOT_PAINTER_H
