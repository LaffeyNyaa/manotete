#ifndef MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_H
#define MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::text_style;

/// Keeps the measured history list in step with the room: a line rewritten in
/// place is re-measured on its own, while a language, width or scale change
/// re-measures everything because it moves the wrap and the localized
/// annotations.
class play_history_measure {
  public:
    /// The localized AI annotations a measured history line draws as its own
    /// small line, bundled so the three views can never be handed over in the
    /// wrong order.
    struct history_notices {
        std::string_view text;
        std::string_view voice;
        std::string_view text_voice;
    };

    /// The name band a named line reserves above its text.
    static constexpr float history_name_height = 28.0F;

    /// The gap between a line's text and the annotation under it.
    static constexpr float history_notice_gap = 3.0F;

    /// The space one line leaves under itself before the next one starts.
    static constexpr float history_entry_gap = 14.0F;

    /// The size of the small Play/Stop button that plays one utterance.
    static constexpr int history_voice_button_size = 14;

    /// The height that button takes out of a row, capped by the row itself.
    static constexpr float history_voice_button_height = 26.0F;

    /// The gap between a row's text column and its voice button column.
    static constexpr float history_voice_column_gap = 12.0F;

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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_H
