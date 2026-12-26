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
#include "manotete/game/ui/state_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// The About page's view state; its fields are defined in `ui/about.h`.
struct about_state;

/// Decides where a new error goes: the dialog on screen keeps its text until it
/// is dismissed, an error arriving while it fades out waits in the queue, and
/// anything beyond the capacity is dropped.
error_admission admit_error(bool visible, bool fading, std::size_t queued);

/// Whether the error dialog shows nothing and its fade fully closed, so its
/// snapshot can be released and the next queued error may take over.
bool error_dialog_idle(bool open, const fade &error);

/// Whether a closed dialog has fully faded out, so its snapshot text may be
/// released without shrinking a panel that is still visible.
bool dialog_released(const fade &value);

struct state_helpers {
    /// Captures the kind the busy dialog reports on the frame it opens, storing
    /// the latched flags in `state`: the panel outlives its job while it fades
    /// out, and by then a job of the other kind may already be running behind
    /// it.
    static void latch_busy_kind(overlay_state &state, bool busy,
                                bool exporting);
};
} // namespace manotete::game::ui

#include "manotete/game/ui/about.h"

#endif // MANOTETE_GAME_UI_STATE_H
