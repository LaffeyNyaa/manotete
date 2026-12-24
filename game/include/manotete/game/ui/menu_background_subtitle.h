#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_H

#include <cstdint>
#include <optional>
#include <string>

#include "manotete/engine/ui/frame.h"

namespace manotete::game::recording {
class playback;
}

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

/// The scene the uttered line came from; empty while no line is on screen.
std::optional<int> menu_subtitle_scene(const menu_subtitle &subtitle);

struct menu_background_subtitle_helpers {
    /// Hides the line and moves `floor_ms` to `playhead_ms`, so the next
    /// watched recording does not show what it played before.
    static void reset_menu_subtitle(menu_subtitle &subtitle,
                                    std::uint64_t playhead_ms);

    /// Latches a newly heard utterance and advances its fade.
    static void advance_menu_subtitle(menu_subtitle &subtitle,
                                      recording::playback &playback,
                                      double delta);

    /// Draws the line over the stage, shadow included.
    static void draw_menu_subtitle(engine::ui::frame &frame,
                                   const menu_subtitle &subtitle);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_H
