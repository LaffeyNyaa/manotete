#ifndef MANOTETE_ENGINE_UI_WIDGET_SCROLL_H
#define MANOTETE_ENGINE_UI_WIDGET_SCROLL_H

#include <cstdint>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"

namespace manotete::engine::ui::widget_detail {
/// Who may take the wheel and the pan for a scrollable surface: a dropdown
/// panel paints above the screen, so only the pointer inside its own box
/// scrolls it, while a region also refuses the wheel an open popup or a focused
/// text area above it already owns.
enum class scroll_scope : std::uint8_t { Region, Popup };

/// Advances one scrollable surface and returns the offset it paints: takes the
/// wheel, the pan and the scrollbar drag, clamps the target and eases the shown
/// offset toward it, so a dropdown panel and a scroll region glide and drag
/// alike. A press on the thumb follows the finger from where it was caught,
/// and a press beside it pages the view, so neither ever snaps the bar under
/// the pointer; see `scrollbar_press`. A grabbed thumb then follows the pointer
/// for as long as it is held and lets go only when the pointer
/// comes up: a touch drag suppresses the click of its own release and outlives
/// a long press while the finger stays down, so ending the drag on either
/// signal would cut a scroll the instant a finger rested or drifted. While a
/// thumb is held the surface refuses the touch pan the same finger produces, so
/// one drag never scrolls the page twice, and it claims the finger so no other
/// surface under it takes the pan either. A panel with nothing to scroll still
/// swallows the wheel because it covers the surface behind it, while a region
/// with nothing to scroll leaves the wheel to the controls inside it.
float update_scroll(frame_state &frame, widget_id id, widget_state &state,
                    const rect &area, const scroll_metrics &metrics,
                    scroll_scope scope);
} // namespace manotete::engine::ui::widget_detail

#endif // MANOTETE_ENGINE_UI_WIDGET_SCROLL_H
