#ifndef MANOTETE_GAME_UI_RECORDING_MANAGER_FLOW_H
#define MANOTETE_GAME_UI_RECORDING_MANAGER_FLOW_H

#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/recording_manager_shared.h"

namespace manotete::game::ui::detail {
/// The recording manager's per-frame flow: the details transition, the report
/// of a finished library operation, and the thumbnail the details panel
/// prefetches for the recording it shows.
struct recording_manager_flow {
    /// Routes the details transition, swapping the painted entry only while the
    /// panel is transparent; returning to the outgoing entry reverses the fade.
    /// @param entry Single element of the caller's collection, read only.
    /// @param state Mutable state updated during the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void update_details(const recording::recording_info *entry,
                               recording_manager_state &state);

    /// Reports a finished library operation under the dialog that asked for it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void report_result(core::game &game, recording_manager_state &state);

    /// Point the details thumbnail at the shown recording and prefetch it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param state Mutable state updated during the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void sync_details_thumbnail(
        core::game &game, const std::vector<recording::recording_info> &entries,
        recording_manager_state &state);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_RECORDING_MANAGER_FLOW_H
