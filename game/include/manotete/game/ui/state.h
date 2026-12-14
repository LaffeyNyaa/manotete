#ifndef MANOTETE_GAME_UI_STATE_H
#define MANOTETE_GAME_UI_STATE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/state_edit.h"
#include "manotete/game/ui/state_join.h"
#include "manotete/game/ui/state_script.h"
#include "manotete/game/ui/state_settings.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/** The About page's view state; its fields are defined in `ui/about.h`. */
struct about_state;

/** One error waiting behind the visible dialog, shown once the previous one
    has finished fading out. */
struct queued_error {
    std::string title;
    std::string message;
};

/** How many errors may wait behind the visible dialog. The newest beyond it is
    dropped, because the failure that arrived first is the one the player still
    has to read. */
inline constexpr std::size_t error_queue_capacity = 8;

/** What showing one more error does to the shared dialog. */
enum class error_admission : std::uint8_t { Show, Queue, Drop };

/** Decides where a new error goes: the dialog on screen keeps its text until it
    is dismissed, an error arriving while it fades out waits in the queue, and
    anything beyond the capacity is dropped. */
error_admission admit_error(bool visible, bool fading, std::size_t queued);

/** Whether the error dialog shows nothing and its fade fully closed, so its
    snapshot can be released and the next queued error may take over. */
bool error_dialog_idle(bool open, const fade &error);

/** Whether a closed dialog has fully faded out, so its snapshot text may be
    released without shrinking a panel that is still visible. */
bool dialog_released(const fade &value);

/** The fps hud and the import dialogs drawn over every screen. */
struct overlay_state {
    fade busy{.current = 0.0f, .target = 0.0f, .speed = 9.0f};
    fade error{.current = 0.0f, .target = 0.0f, .speed = 9.0f};
    fade hud_fade{.current = 0.0f, .target = 0.0f, .speed = 8.0f};

    /** The job kind the busy panel is showing, frozen when it opened. */
    bool busy_open = false;

    bool busy_exporting = false;

    /** The texts the error dialog draws, frozen when it opened, so an error
        arriving during the fade-out cannot rewrite a message still on
        screen. */
    std::string error_title;

    std::string error_message;

    /** Errors that arrived while the previous one was still fading out. */
    std::vector<queued_error> error_queue;
};

/** Captures the kind the busy dialog reports on the frame it opens, storing the
    latched flags in `state`: the panel outlives its job while it fades out, and
    by then a job of the other kind may already be running behind it. */
void latch_busy_kind(overlay_state &state, bool busy, bool exporting);

/** Clears the transient dialogs the screen a transition just left owned: its
    confirmations and finished package messages must not leak into the next
    screen. Running import, export and video jobs, and the shared error dialog,
    belong to the game rather than to a screen, so they survive. */
void clear_departed_screen_dialogs(core::state &game);
} // namespace manotete::game::ui

#include "manotete/game/ui/about.h"

#endif // MANOTETE_GAME_UI_STATE_H
