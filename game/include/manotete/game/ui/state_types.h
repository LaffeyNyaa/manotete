#ifndef MANOTETE_GAME_UI_STATE_TYPES_H
#define MANOTETE_GAME_UI_STATE_TYPES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/game/ui/fade.h"

namespace manotete::game::ui {
/// One error waiting behind the visible dialog, shown once the previous one
/// has finished fading out.
struct queued_error {
    std::string title;
    std::string message;
};

/// How many errors may wait behind the visible dialog. The newest beyond it is
/// dropped, because the failure that arrived first is the one the player still
/// has to read.
inline constexpr std::size_t error_queue_capacity = 8;

enum class error_admission : std::uint8_t { Show, Queue, Drop };

/// The fps hud and the import dialogs drawn over every screen.
struct overlay_state {
    fade busy{.current = 0.0F, .target = 0.0F, .speed = 9.0F};
    fade error{.current = 0.0F, .target = 0.0F, .speed = 9.0F};
    fade hud_fade{.current = 0.0F, .target = 0.0F, .speed = 8.0F};

    /// The job kind the busy panel is showing, frozen when it opened.
    bool busy_open = false;

    bool busy_exporting = false;

    /// The texts the error dialog draws, frozen when it opened, so an error
    /// arriving during the fade-out cannot rewrite a message still on
    /// screen.
    std::string error_title;

    std::string error_message;

    /// Errors that arrived while the previous one was still fading out.
    std::vector<queued_error> error_queue;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STATE_TYPES_H
