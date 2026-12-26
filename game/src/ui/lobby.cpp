#include "manotete/game/net/lobby.h"

#include <memory>
#include <optional>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_internal_types.h"
#include "manotete/game/ui/lobby_join_panel.h"
#include "manotete/game/ui/lobby_list.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;

namespace theme = engine::ui::theme;

join_variant desired_variant(const core::game &game) {
    const net::session *current = game.session();

    if (current == nullptr) {
        return join_variant::Form;
    }

    switch (current->context().current_stage) {
    case net::stage::Preview:
        return join_variant::Preview;

    case net::stage::Closed:
        return join_variant::Failed;

    default:
        return join_variant::Connecting;
    }
}
} // namespace

void ui::lobby_host::draw_join() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (game.join_view() == nullptr) {
        game.join_view_slot() = std::make_unique<join_state>();
    }

    join_state &view = *game.join_view();

    const bool dialog_open = server_dialogs_open(view);

    if (!dialog_open && !view.leave_pending && escape_pressed(frame)) {
        game.screens().set_screen(core::screen::Menu);
    }

    std::optional<input_block> header_guard;

    if (dialog_open) {
        header_guard.emplace(frame);
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::menuJoinGame),
            !view.leave_pending)) {
        game.screens().set_screen(core::screen::Menu);
    }

    header_guard.reset();

    const int wanted = static_cast<int>(desired_variant(game));

    detail::lobby_join_panel::advance_join_view(game, frame, view, wanted);

    const auto shown = static_cast<join_variant>(view.variant);
    const float opacity = view.fade.alpha();

    const bool ready = !dialog_open && !view.leave_pending &&
                       view.variant == wanted && view.fade.current >= 1.0F;

    if (shown == join_variant::Form && !view.refreshed) {
        view.refreshed = true;
        game.refresh_saved_servers();
    }

    {
        std::optional<input_block> guard;

        if (!ready) {
            guard.emplace(frame);
        }

        if (shown == join_variant::Form) {
            game.lobby_ui().draw_server_list(opacity, ready);
        } else {
            detail::lobby_join_panel::draw_joined_panel(game, view, frame,
                                                        shown, opacity);
        }
    }

    detail::lobby_join_panel::draw_server_dialogs(game, frame, view);

    screen_helpers::advance_fade(frame, view.add_modal);
    screen_helpers::advance_fade(frame, view.delete_modal);
}
} // namespace manotete::game::ui
