#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/menu_background_subtitle.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/overlay_drawer.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
bool overlay_blocking(const core::game &game) {
    // A dialog that is still fading out keeps the screen below non-interactive
    // too, or a click would pass through the translucent panel.
    if (game.overlays() != nullptr &&
        (game.overlays()->busy.visible() || game.overlays()->error.visible())) {
        return true;
    }

    return game.import_job() != nullptr || game.packages().busy() ||
           game.packages().export_busy() || game.dialogs().error_open() ||
           (game.script_view() != nullptr &&
            game.script_view()->video_export.job != nullptr);
}

void ui::screen_host::draw_overlays() const {
    core::game &game = owner();

    if (game.overlays() == nullptr) {
        game.overlays_slot() = std::make_unique<overlay_state>();
    }

    overlay_state &state = *game.overlays();

    frame &frame = game.ui()->frame();

    frame.deferred().queue_readout(
        [&game, &state] { detail::overlay_drawer::draw_hud(game, state); });

    if (game.backdrop().current() != nullptr &&
        game.screens().current_screen() != core::screen::Replay) {
        frame.deferred().queue_readout([&game] {
            menu_background_subtitle_helpers::draw_menu_subtitle(
                game.ui()->frame(), game.backdrop().current()->subtitle());
        });
    }

    const bool busy = game.import_job() != nullptr || game.packages().busy() ||
                      game.packages().export_busy();

    const bool error = !busy && game.dialogs().error_open();

    state_helpers::latch_busy_kind(state, busy, game.packages().export_busy());

    state.busy.sync(busy);
    state.error.sync(error);
    screen_helpers::advance_fade(frame, state.busy);
    screen_helpers::advance_fade(frame, state.error);

    if (error_dialog_idle(game.dialogs().error_open(), state.error)) {
        state.error_title.clear();
        state.error_message.clear();

        if (!state.error_queue.empty()) {
            state.error_title = std::move(state.error_queue.front().title);

            state.error_message = std::move(state.error_queue.front().message);

            state.error_queue.erase(state.error_queue.begin());
            game.dialogs().set_error_open(true);
        }
    }

    if (state.busy.visible()) {
        frame.deferred().queue_popup([&game, &state] {
            detail::overlay_drawer::draw_busy(game, state);
        });
    } else if (state.error.visible()) {
        frame.deferred().queue_popup([&game, &state, interactive = error] {
            detail::overlay_drawer::draw_error(game, state, interactive);
        });
    }

    if (game.script_view() != nullptr &&
        game.script_view()->video_export.job != nullptr) {
        frame.deferred().queue_popup(
            [&game] { game.script_work_ui().draw_progress(); });
    }
}
} // namespace manotete::game::ui
