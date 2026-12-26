#ifndef MANOTETE_GAME_UI_PLAY_TIMELINE_METER_H
#define MANOTETE_GAME_UI_PLAY_TIMELINE_METER_H

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The painted meter of the replay timeline: the colour it takes from the seek
/// press and the rounded fill it draws over the track.
class play_timeline_meter {
  public:
    /// Advances the seek press glide and returns the blue the meter takes from
    /// how far the grab has lifted.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param dragging True while the bar is being dragged.
    /// @return The meter colour for this frame.
    /// @throws std::bad_alloc when the frame's widget state allocates.
    static engine::ui::color color(frame &frame, bool dragging);

    /// Fills the played fraction of the track, rounded at both ends.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param bar Track rectangle in logical pixels.
    /// @param fraction Played share, clamped before the call.
    /// @param meter Colour the fill takes.
    /// @throws std::bad_alloc when drawing allocates.
    static void fill(frame &frame, const rect &bar, float fraction,
                     const engine::ui::color &meter);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PLAY_TIMELINE_METER_H
