#ifndef MANOTETE_GAME_UI_THUMBNAIL_REVEAL_H
#define MANOTETE_GAME_UI_THUMBNAIL_REVEAL_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/fade.h"

namespace manotete::game::ui {
using engine::ui::frame;

struct thumbnail_reveal_helpers {
    /// Drives a thumbnail grid's shared reveal — the settle gate plus the fade
    /// every VRAM-revealed grid repeats. Call it once a frame with the grid's
    /// fade and the settled flag after polling; it points the fade at whether
    /// the images have landed, advances it, and returns the opacity the grid
    /// paints with. The caller still decides loading-placeholder-versus-content
    /// from `ready` and passes that opacity into the card grid, which withholds
    /// input until it reaches one. `hold_black` snaps the fade shut while the
    /// images are still loading, so a grid never pops in part way through its
    /// fade; the card list leaves it false so an in-progress reveal keeps
    /// sliding as its set changes.
    static float advance_thumbnail_reveal(frame &frame, fade &value, bool ready,
                                          bool hold_black);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_THUMBNAIL_REVEAL_H
