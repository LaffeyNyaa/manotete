#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

using engine::ui::frame_state;

/** Routes the details transition, swapping the painted entry only while the
    panel is transparent; returning to the outgoing entry reverses the fade. */
void update_details(const recording::recording_info *entry,
                    recording_manager_state &state) {
    const std::string wanted =
        entry == nullptr ? std::string{} : entry->directory;

    if (state.details_phase == recording_details_phase::Out &&
        state.details_fade.settled()) {
        state.details_directory = wanted;

        state.details_phase = wanted.empty() ? recording_details_phase::None
                                             : recording_details_phase::In;

        state.details_fade.target = wanted.empty() ? 0.0F : 1.0F;
        state.details_fade.speed = 1.0F / recording_detail_fade_in_seconds;
    } else if (wanted != state.details_directory) {
        if (state.details_fade.current <= 0.0F) {
            state.details_directory = wanted;

            state.details_phase = wanted.empty() ? recording_details_phase::None
                                                 : recording_details_phase::In;

            state.details_fade.target = wanted.empty() ? 0.0F : 1.0F;
            state.details_fade.speed = 1.0F / recording_detail_fade_in_seconds;
        } else {
            state.details_phase = recording_details_phase::Out;
            state.details_fade.target = 0.0F;
            state.details_fade.speed = 1.0F / recording_detail_fade_out_seconds;
        }
    } else if (state.details_phase == recording_details_phase::Out) {
        state.details_phase = recording_details_phase::In;
        state.details_fade.target = 1.0F;
        state.details_fade.speed = 1.0F / recording_detail_fade_in_seconds;
    }

    if (state.details_phase == recording_details_phase::In &&
        state.details_fade.settled()) {
        state.details_phase = recording_details_phase::None;
    }
}

/** Reports a finished library operation under the dialog that asked for it. */
void report_result(core::state &game, recording_manager_state &state) {
    const recording::library_result result = game.recordings->take_result();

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

        show_error(game, std::string(engine::i18n::tr(title)), result.message);
    }

    state.pending_action = recording_manager_state::action::None;
}
} // namespace

void enter_recording_manager(core::state &game) {
    game.recording_view = std::make_unique<recording_manager_state>();

    game.return_menu_confirm_open = false;
    game.return_menu_confirm_alpha = 0.0F;

    game.recordings->refresh();
}

/** Point the details thumbnail at the shown recording and prefetch it. */
void sync_details_thumbnail(
    core::state &game, const std::vector<recording::recording_info> &entries,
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
        state.thumbnail_fade.current = 0.0F;
        state.thumbnail_fade.target = 0.0F;

        if (!shown_thumbnail.empty()) {
            game.assets->prefetch(shown_thumbnail);
        }
    }

    if (shown_thumbnail.empty() || game.assets->settled(shown_thumbnail)) {
        state.thumbnail_fade.target = 1.0F;
    }
}

void draw_recording_manager(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.recording_view == nullptr) {
        game.recording_view = std::make_unique<recording_manager_state>();
    }

    recording_manager_state &state = *game.recording_view;

    game.recordings->update();

    report_result(game, state);

    if (game.recordings->consume_changed()) {
        clamp_selection(game, state);
        reset_scroll(frame, state);
        state.reveal_selection = true;
    }

    clamp_selection(game, state);

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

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
            game.assets->prefetch(wanted_thumbnail);
        }
    }

    sync_details_thumbnail(game, entries, state);

    advance_fade(frame, state.thumbnail_fade);
    advance_fade(frame, state.details_fade);
    update_details(selected, state);

    const bool modal_active =
        state.rename_open || state.delete_open ||
        state.rename_modal.target > 0.0F || state.rename_modal.current > 0.0F ||
        state.delete_modal.target > 0.0F || state.delete_modal.current > 0.0F;

    if (modal_active && consume_escape(frame)) {
        state.rename_open = false;
        state.rename_modal.target = 0.0F;
        state.delete_open = false;
        state.delete_modal.target = 0.0F;
        frame.focus_id = 0;
    }

    frame.draw->fill(frame.viewport, theme::backdrop);

    std::optional<input_block> guard;

    if (modal_active) {
        guard.emplace(frame);
    }

    if (page_header(frame, engine::i18n::tr(key::menuRecordingManager), true)) {
        core::set_screen(game, core::screen::Menu);
    }

    const column_boxes boxes = column_layout(frame);

    draw_list_column(game, frame, state, boxes);
    draw_details_column(game, frame, state, boxes);

    guard.reset();

    if (state.rename_open || state.rename_modal.target > 0.0F ||
        state.rename_modal.current > 0.0F) {
        draw_rename_dialog(game, frame, state);
    }

    if (state.delete_open || state.delete_modal.target > 0.0F ||
        state.delete_modal.current > 0.0F) {
        draw_delete_dialog(game, frame, state);
    }

    advance_fade(frame, state.rename_modal);
    advance_fade(frame, state.delete_modal);
}
} // namespace manotete::game::ui
