#include "manotete/game/ui/recording_manager_flow.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui::detail {
namespace {
namespace key = engine::i18n::key;
} // namespace

/// Routes the details transition, swapping the painted entry only while the
/// panel is transparent; returning to the outgoing entry reverses the fade.
/// @param entry Single element of the caller's collection, read only.
/// @param state Mutable state updated during the call.
/// @throws std::bad_alloc when allocating state or buffers.
void recording_manager_flow::update_details(
    const recording::recording_info *entry, recording_manager_state &state) {
    const std::string wanted =
        entry == nullptr ? std::string{} : entry->directory;

    if (state.details_phase == recording_details_phase::Out &&
        state.details_fade.settled()) {
        state.details_directory = wanted;

        state.details_phase = wanted.empty() ? recording_details_phase::None
                                             : recording_details_phase::In;

        state.details_fade.sync(!wanted.empty());
        state.details_fade.speed = 1.0F / recording_detail_fade_in_seconds;
    } else if (wanted != state.details_directory) {
        if (!state.details_fade.visible()) {
            state.details_directory = wanted;

            state.details_phase = wanted.empty() ? recording_details_phase::None
                                                 : recording_details_phase::In;

            state.details_fade.sync(!wanted.empty());
            state.details_fade.speed = 1.0F / recording_detail_fade_in_seconds;
        } else {
            state.details_phase = recording_details_phase::Out;
            state.details_fade.sync(false);
            state.details_fade.speed = 1.0F / recording_detail_fade_out_seconds;
        }
    } else if (state.details_phase == recording_details_phase::Out) {
        state.details_phase = recording_details_phase::In;
        state.details_fade.sync(true);
        state.details_fade.speed = 1.0F / recording_detail_fade_in_seconds;
    }

    if (state.details_phase == recording_details_phase::In &&
        state.details_fade.settled()) {
        state.details_phase = recording_details_phase::None;
    }
}

/// Reports a finished library operation under the dialog that asked for it.
/// @param game Game services supplying state, settings and engine handles.
/// @param state Mutable state updated during the call.
/// @throws std::bad_alloc when allocating state or buffers.
void recording_manager_flow::report_result(core::game &game,
                                           recording_manager_state &state) {
    const recording::library_result result =
        game.recordings().library()->take_result();

    if (!result.ready) {
        return;
    }

    if (!result.ok) {
        std::string_view title = key::errImportFailed;

        switch (state.pending_action) {
        case recording_manager_state::action::Rename:
            title = key::recordingRenameTitle;
            break;
        case recording_manager_state::action::Delete:
            title = key::commonDelete;
            break;
        case recording_manager_state::action::Import:
            title = key::dialogImportTitle;
            break;
        case recording_manager_state::action::Export:
            title = key::dialogExportTitle;
            break;
        case recording_manager_state::action::None:
            break;
        }

        game.screens_ui().show_error(std::string(engine::i18n::tr(title)),
                                     result.message);
    }

    state.pending_action = recording_manager_state::action::None;
}

/// Point the details thumbnail at the shown recording and prefetch it.
/// @param game Game services supplying state, settings and engine handles.
/// @param entries Caller-owned list of entries to inspect or extend.
/// @param state Mutable state updated during the call.
/// @throws std::bad_alloc when allocating state or buffers.
void recording_manager_flow::sync_details_thumbnail(
    core::game &game, const std::vector<recording::recording_info> &entries,
    recording_manager_state &state) {
    const recording::recording_info *shown = nullptr;

    for (const recording::recording_info &entry : entries) {
        if (entry.directory == state.details_directory) {
            shown = &entry;
            break;
        }
    }

    const std::string shown_thumbnail =
        shown == nullptr ? std::string{} : thumbnail_path(*shown);

    if (state.thumbnail_path_shown != shown_thumbnail) {
        state.thumbnail_path_shown = shown_thumbnail;
        state.thumbnail_fade.reset();

        if (!shown_thumbnail.empty()) {
            game.assets()->prefetch(shown_thumbnail);
        }
    }

    if (shown_thumbnail.empty() || game.assets()->settled(shown_thumbnail)) {
        state.thumbnail_fade.sync(true);
    }
}
} // namespace manotete::game::ui::detail
