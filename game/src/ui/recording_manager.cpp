#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_flow.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
namespace {
using detail::recording_manager_flow;
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
using engine::ui::frame;
} // namespace

void ui::lobby_host::enter_recording_manager() const {
    core::game &game = owner();
    game.recording_view_slot() = std::make_unique<recording_manager_state>();

    game.return_menu_confirm_open() = false;
    game.return_menu_confirm_alpha() = 0.0F;

    game.recordings().library()->refresh();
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

    recording_manager_flow::report_result(game, state);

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

    recording_manager_flow::sync_details_thumbnail(game, entries, state);

    screen_helpers::advance_fade(frame, state.thumbnail_fade);
    screen_helpers::advance_fade(frame, state.details_fade);
    recording_manager_flow::update_details(selected, state);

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
