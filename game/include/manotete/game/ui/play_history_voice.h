#ifndef MANOTETE_GAME_UI_PLAY_HISTORY_VOICE_H
#define MANOTETE_GAME_UI_PLAY_HISTORY_VOICE_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The voice control of one history row: the small Play/Stop button that plays
/// a single utterance, and the disabled placeholder a restored line keeps
/// because its recording is no longer here.
class play_history_voice {
  public:
    /// Paints one voice control and reports the press, so the caller decides
    /// what playing it means for the row.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param body Inner body rectangle in logical pixels.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param label Display label drawn for the control.
    /// @param enabled True when the control accepts input.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @return True when the button was pressed this frame.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static bool draw(frame &frame, const rect &body, engine::ui::widget_id id,
                     const rect &box, std::string_view label, bool enabled,
                     float opacity);

    /// Draws the disabled control of a line whose recording did not survive,
    /// so the row still shows that the voice existed.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param body Inner body rectangle in logical pixels.
    /// @param paint Precomputed colours and geometry for the row.
    /// @param entry Single element of the caller's collection, read only.
    /// @param measured Read-only history_layout_entry borrowed for the call.
    /// @param y Vertical cursor in logical pixels, advanced by the call.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static void draw_restored(frame &frame, const rect &body,
                              const history_paint &paint,
                              const play::history_line &entry,
                              const history_layout_entry &measured, float y);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PLAY_HISTORY_VOICE_H
