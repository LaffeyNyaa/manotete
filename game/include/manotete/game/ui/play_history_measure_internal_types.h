#ifndef MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::ui {
/// The localized AI annotations a measured history line draws as its own small
/// line, bundled so the three views can never be handed over in the wrong
/// order.
struct history_notices {
    std::string_view text;
    std::string_view voice;
    std::string_view text_voice;
};

/// The name band a named line reserves above its text.
inline constexpr float history_name_height = 28.0F;

/// The gap between a line's text and the annotation under it.
inline constexpr float history_notice_gap = 3.0F;

/// The space one line leaves under itself before the next one starts.
inline constexpr float history_entry_gap = 14.0F;

/// The size of the small Play/Stop button that plays one utterance.
inline constexpr int history_voice_button_size = 14;

/// The height that button takes out of a row, capped by the row itself.
inline constexpr float history_voice_button_height = 26.0F;

/// The gap between a row's text column and its voice button column.
inline constexpr float history_voice_column_gap = 12.0F;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_HISTORY_MEASURE_INTERNAL_TYPES_H
