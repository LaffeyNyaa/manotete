#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_TYPES_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_TYPES_H

#include <cstdint>
#include <optional>
#include <string>

namespace manotete::game::ui {
/// One line of background chatter and its fade, latched from the watched
/// recording so it outlives nothing.
struct menu_subtitle {
    enum class phase : std::uint8_t { Hidden, FadeIn, Hold, FadeOut };

    phase state = phase::Hidden;
    float alpha = 0.0F;
    bool shown = false;
    bool voiced = false;
    bool voice_seen = false;
    std::uint64_t dialog_ms = 0;
    std::optional<int> scene;

    /// The playhead the watched recording jumped to: an utterance older than it
    /// was spoken before the backdrop started watching and must not be shown,
    /// unless its voice still sounds past that point.
    std::uint64_t floor_ms = 0;

    std::string line;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_TYPES_H
