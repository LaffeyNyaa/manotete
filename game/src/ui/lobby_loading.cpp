#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_loading_panel.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;

namespace theme = engine::ui::theme;
} // namespace

void ui::lobby_host::draw_loading() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    net::session *current = game.session();
    bool leaving = false;

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (current == nullptr) {
        game.screens().set_screen(core::screen::Menu);
        return;
    }

    if (current->context().current_stage == net::stage::Playing) {
        game.reset_play();
        game.screens().set_screen(core::screen::PlayState);
        leaving = true;
    } else if (current->context().current_stage == net::stage::Preview &&
               !current->context().claim_requested &&
               !game.screens().transition_pending()) {
        game.screens().set_screen(core::screen::RoleSelect);
        leaving = true;
    }

    if (leaving) {
        frame.focus().set_interactive(false);
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::loadingTitle)) &&
        !leaving) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (current->context().current_stage == net::stage::Closed) {
        detail::lobby_loading_panel::draw_closed(frame, *current);
        return;
    }

    detail::lobby_loading_panel::draw_progress(frame, *current);
}
} // namespace manotete::game::ui
