#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
namespace {
struct recording_manager_local {
    static void report_result(core::game &game, recording_manager_state &state);

    static void sync_details_thumbnail(
        core::game &game, const std::vector<recording::recording_info> &entries,
        recording_manager_state &state);

    static void update_details(const recording::recording_info *entry,
                               recording_manager_state &state);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

using engine::ui::frame;

/// Routes the details transition, swapping the painted entry only while the
/// panel is transparent; returning to the outgoing entry reverses the fade.
/// @param entry Single element of the caller's collection, read only.
/// @param state Mutable state updated during the call.
/// @throws std::bad_alloc when allocating state or buffers.
void recording_manager_local::update_details(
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
void recording_manager_local::report_result(core::game &game,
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
} // namespace

void ui::lobby_host::enter_recording_manager() const {
    core::game &game = owner();
    game.recording_view_slot() = std::make_unique<recording_manager_state>();

    game.return_menu_confirm_open() = false;
    game.return_menu_confirm_alpha() = 0.0F;

    game.recordings().library()->refresh();
}

/// Point the details thumbnail at the shown recording and prefetch it.
/// @param game Game services supplying state, settings and engine handles.
/// @param entries Caller-owned list of entries to inspect or extend.
/// @param state Mutable state updated during the call.
/// @throws std::bad_alloc when allocating state or buffers.
void recording_manager_local::sync_details_thumbnail(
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

void ui::lobby_host::draw_recording_manager() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    if (game.recording_view() == nullptr) {
        game.recording_view_slot() =
            std::make_unique<recording_manager_state>();
    }

    recording_manager_state &state = *game.recording_view();

    game.recordings().library()->update();

    recording_manager_local::report_result(game, state);

    if (game.recordings().library()->consume_changed()) {
        game.lobby_ui().clamp_selection(state);
        recording_manager_shared_helpers::reset_scroll(frame, state);
        state.reveal_selection = true;
    }

    game.lobby_ui().clamp_selection(state);

    const std::vector<recording::recording_info> &entries =
        game.recordings().library()->entries();

    const recording::recording_info *selected =
        state.selected < entries.size() ? &entries.at(state.selected) : nullptr;

    const std::string selected_directory =
        selected == nullptr ? std::string{} : selected->directory;

    if (state.shown_directory != selected_directory) {
        state.shown_directory = selected_directory;
        state.reveal_selection = true;

        const std::string wanted_thumbnail =
            selected == nullptr ? std::string{} : thumbnail_path(*selected);

        if (!wanted_thumbnail.empty()) {
            game.assets()->prefetch(wanted_thumbnail);
        }
    }

    recording_manager_local::sync_details_thumbnail(game, entries, state);

    screen_helpers::advance_fade(frame, state.thumbnail_fade);
    screen_helpers::advance_fade(frame, state.details_fade);
    recording_manager_local::update_details(selected, state);

    const bool modal_active = state.rename_open || state.delete_open ||
                              state.rename_modal.alive() ||
                              state.delete_modal.alive();

    if (modal_active && screen_helpers::consume_escape(frame)) {
        state.rename_open = false;
        state.rename_modal.sync(false);
        state.delete_open = false;
        state.delete_modal.sync(false);
        frame.focus().set_focus_id(0);
    }

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    std::optional<input_block> guard;

    if (modal_active) {
        guard.emplace(frame);
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(key::menuRecordingManager), true)) {
        game.screens().set_screen(core::screen::Menu);
    }

    const column_boxes boxes = column_layout(frame);

    game.lobby_ui().draw_list_column(frame, state, boxes);
    game.lobby_ui().draw_details_column(frame, state, boxes);

    guard.reset();

    if (state.rename_open || state.rename_modal.alive()) {
        game.lobby_ui().draw_rename_dialog(frame, state);
    }

    if (state.delete_open || state.delete_modal.alive()) {
        game.lobby_ui().draw_delete_dialog(frame, state);
    }

    screen_helpers::advance_fade(frame, state.rename_modal);
    screen_helpers::advance_fade(frame, state.delete_modal);
}
} // namespace manotete::game::ui
