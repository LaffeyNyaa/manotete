#include <memory>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/settings_page.h"
#include "manotete/game/ui/state_settings.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
} // namespace

void ui::screen_host::draw_settings() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    if (game.settings_view() == nullptr) {
        game.settings_view_slot() = std::make_unique<settings_state>();
    }

    settings_state &state = *game.settings_view();

    const bool settled = detail::settings_page::settled(state);

    if (settled && escape_pressed(frame)) {
        if (frame.focus().focus_id() != 0) {
            screen_helpers::consume_escape(frame);
            frame.focus().set_focus_id(0);
        } else if (state.display_open || state.language_open) {
            screen_helpers::consume_escape(frame);
            state.display_open = false;
            state.language_open = false;
        }
    }

    const bool back = screen_helpers::page_header(
        frame, engine::i18n::tr(engine::i18n::key::menuSettings));

    if (settled && back) {
        game.save_settings();
        game.screens().set_screen(core::screen::Menu);
    }

    detail::settings_page::draw(game, state, settled);
}
} // namespace manotete::game::ui
