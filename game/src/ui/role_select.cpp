#include <memory>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/role_select_page.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
namespace theme = engine::ui::theme;
} // namespace

void ui::lobby_host::draw_role_select() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    net::session *current = game.session();
    bool leaving = false;

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (current == nullptr) {
        game.screens().set_screen(core::screen::Menu);
        return;
    }

    if (current->context().current_stage != net::stage::Closed) {
        game.enter_room();
    }

    if (current->context().current_stage == net::stage::Playing) {
        game.reset_play();
        game.screens().set_screen(core::screen::PlayState);
        leaving = true;
    } else if (current->context().claim_requested &&
               current->context().current_stage != net::stage::Preview) {
        game.screens().set_screen(core::screen::Loading);
        leaving = true;
    }

    if (leaving) {
        frame.focus().set_interactive(false);
    }

    if (game.role_view() == nullptr) {
        game.role_view_slot() = std::make_unique<role_select_state>();
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::roleSelectTitle)) &&
        !leaving) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        game.screens().set_screen(core::screen::Menu);
    }

    const rect body = page_area(frame);

    const float summary_top =
        body.y + header_height + role_select_page::role_summary_gap;

    role_select_page::draw_summary(frame, *current,
                                   {.x = body.x, .y = summary_top});

    const rect scroll{
        .x = body.x,
        .y = summary_top + role_select_page::role_summary_line +
             role_select_page::role_scroll_gap,
        .w = body.w,
        .h = body.bottom() - summary_top - role_select_page::role_summary_line -
             role_select_page::role_scroll_gap -
             role_select_page::role_observer_button_height -
             role_select_page::role_observer_button_gap,
    };

    frame.surfaces().panel_surface(
        scroll, {
                    .face = theme::panel,
                    .line = theme::border,
                    .radius = role_select_page::role_scroll_radius,
                });

    role_select_page::draw_role_select_cards(
        game, frame, {.scroll = scroll, .body = body}, leaving);
}
} // namespace manotete::game::ui
