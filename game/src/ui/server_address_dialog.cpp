#include "manotete/game/ui/server_address_dialog.h"

#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
namespace {
namespace theme = engine::ui::theme;
} // namespace

void server_address_dialog::draw_add_error(frame &frame, const join_state &view,
                                           const rect &box, float opacity) {
    const bool error = !view.add_error.empty();

    const std::string_view text =
        error ? std::string_view(view.add_error)
              : engine::i18n::tr(engine::i18n::key::serverAddressHint);

    screen_helpers::label(
        frame, box, text, theme::small_size,
        (error ? theme::error : theme::secondary).scaled_alpha(opacity));
}

void server_address_dialog::submit_address(core::game &game, join_state &view) {
    switch (game.add_saved_server(view.add_address)) {
    case net::server_edit::Ok:
        view.add_modal.sync(false);

        if (!game.settings().lobby_servers.empty()) {
            view.selected = game.settings().lobby_servers.size() - 1;
        }

        game.refresh_saved_servers();
        break;

    case net::server_edit::Invalid:
        view.add_error.assign(
            engine::i18n::tr(engine::i18n::key::serverAddressInvalid));

        break;

    case net::server_edit::Duplicate:
        view.add_error.assign(
            engine::i18n::tr(engine::i18n::key::serverDuplicate));

        break;

    case net::server_edit::Full:
        view.add_error.assign(
            engine::i18n::tr(engine::i18n::key::serverLimitReached));

        break;
    }
}
} // namespace manotete::game::ui::detail
