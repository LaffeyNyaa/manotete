#ifndef MANOTETE_GAME_UI_PLAY_NOTICE_STACK_H
#define MANOTETE_GAME_UI_PLAY_NOTICE_STACK_H

#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui {
using engine::ui::frame;

/// The top-screen notice stack: it advances each row through its fade in, hold
/// and fade out, caps how many ride at once, measures their boxes, hands the
/// lines that no longer fit the screen to their fade out and places the
/// survivors from the top margin down.
class play_notice_stack {
  public:
    /// A notice's box, measured before any of them is placed: the stack can
    /// only be trimmed against heights that are already known.
    struct notice_measure {
        float inner_width = 0.0F;
        float text_height = 0.0F;
        float box_width = 0.0F;
        float box_height = 0.0F;
    };

    /// Moves one notice through its phases: fading in to full opacity, holding
    /// for three seconds, then fading out until it may be dropped.
    /// @param notice Notice to advance in place.
    /// @param dt Elapsed seconds since the previous frame.
    static void advance(play_notice &notice, float dt);

    /// Hands the oldest live notices beyond the count limit to their fade out,
    /// so the stack never grows past what one glance can read.
    /// @param notices The stack to trim in place.
    static void limit(std::vector<play_notice> &notices);

    /// Measures every notice in the stack once, so placing them later reuses
    /// the boxes their text wrapped into.
    /// @param frame Current UI frame whose text measures the boxes.
    /// @param notices The stack to measure.
    /// @return One measured box per notice, in stack order.
    /// @throws std::bad_alloc when the measurement list grows.
    static std::vector<notice_measure>
    measure(frame &frame, const std::vector<play_notice> &notices);

    /// Hands the lines that fall out of the band to their fade out, starting
    /// from the oldest, so what the player still has time to read is always the
    /// most recent part of the room.
    /// @param notices The stack to trim in place.
    /// @param measures The boxes measured for this frame.
    /// @param budget Height the whole stack may take.
    static void trim(std::vector<play_notice> &notices,
                     const std::vector<notice_measure> &measures, float budget);

    /// Places one notice under the ones above it, easing it from where it sat
    /// last frame, and paints its panel and text.
    /// @param frame Current UI frame whose surface draws the notice.
    /// @param notice Notice to place and paint in place.
    /// @param measure The box measured for this notice.
    /// @param next_y Top edge the following notice starts on, advanced by the
    /// call.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static void layout(frame &frame, play_notice &notice,
                       const notice_measure &measure, float &next_y);

  private:
    /// Measures one notice's wrapped text and the panel around it.
    /// @param frame Current UI frame whose text measures the box.
    /// @param notice Notice whose text and opacity are measured.
    /// @return The measured box.
    static notice_measure measure_one(frame &frame, const play_notice &notice);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_NOTICE_STACK_H
