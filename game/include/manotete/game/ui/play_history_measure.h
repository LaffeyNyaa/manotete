#ifndef MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_H
#define MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_history_measure_internal_types.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::text_style;

/// Keeps the measured history list in step with the room: a line rewritten in
/// place is re-measured on its own, while a language, width or scale change
/// re-measures everything because it moves the wrap and the localized
/// annotations.
class play_history_measure {
  public:
    /// Brings the layout's entries up to the room's history, measuring only the
    /// lines a revision, an id or a source hash says have changed.
    /// @param room Room state providing players, roles and history.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param body_style Read-only text_style borrowed for the call.
    /// @param small_style Read-only text_style borrowed for the call.
    /// @param text_width Scalar value in text width, in the units of the
    /// surrounding layout.
    /// @param language Borrowed UTF-8 text; must outlive the call.
    /// @param notices Read-only bundle of the localized annotations.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void refresh(const play::room &room, frame &frame,
                        history_layout_view &layout,
                        const text_style &body_style,
                        const text_style &small_style, float text_width,
                        std::string_view language,
                        const history_notices &notices);

  private:
    /// Measures one history row: its blocks, annotation and wrapped heights.
    /// @param entry Single element of the caller's collection, read only.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param body_style Read-only text_style borrowed for the call.
    /// @param small_style Read-only text_style borrowed for the call.
    /// @param text_width Scalar value in text width, in the units of the
    /// surrounding layout.
    /// @param notices Read-only bundle of the localized annotations.
    /// @return The measured row.
    /// @throws std::bad_alloc when copying a line or measuring a wrap.
    static history_layout_entry
    measure_entry(const play::history_line &entry, frame &frame,
                  const text_style &body_style, const text_style &small_style,
                  float text_width, const history_notices &notices);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_H
