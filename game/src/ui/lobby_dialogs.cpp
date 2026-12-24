#include "manotete/game/ui/lobby_dialogs.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct lobby_dialogs_local {
    static void submit_address(core::game &game, join_state &view);

    static void draw_add_error(frame &frame, const join_state &view,
                               const rect &box, float opacity);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
namespace theme = engine::ui::theme;

constexpr float local_dialog_width = 460.0F;
constexpr float field_gap = 10.0F;
constexpr float error_height = 22.0F;
constexpr float footer_gap = 16.0F;

float address_dialog_height() {
    return dialog_content_top + row_gap + engine::ui::row_height + field_gap +
           error_height + footer_gap + theme::modal_footer_height +
           dialog_padding + theme::stroke;
}

void lobby_dialogs_local::draw_add_error(frame &frame, const join_state &view,
                                         const rect &box, float opacity) {
    const bool error = !view.add_error.empty();

    const std::string_view text =
        error ? std::string_view(view.add_error)
              : engine::i18n::tr(engine::i18n::key::serverAddressHint);

    screen_helpers::label(
        frame, box, text, theme::small_size,
        (error ? theme::error : theme::secondary).scaled_alpha(opacity));
}

void lobby_dialogs_local::submit_address(core::game &game, join_state &view) {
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
} // namespace

void ui::lobby_host::draw_server_add_dialog(frame &frame, float opacity,
                                            bool interactive) const {
    core::game &game = owner();
    join_state &view = *game.join_view();

    const float height = address_dialog_height();

    const dialog_window shell(
        frame,
        {
            .width = local_dialog_width,
            .height = height,
        },
        engine::i18n::tr(engine::i18n::key::serverAddTitle), opacity,
        interactive && opacity >= 1.0F);

    const float alpha = shell.alpha();
    const rect content = shell.content();
    const bool ready = shell.ready();

    const row_boxes row = split_row(content, content.y + row_gap);

    screen_helpers::field_label(
        frame, row.label, engine::i18n::tr(engine::i18n::key::labelAddress),
        alpha);

    const widget_id address_id = widget_key("server-add-address");

    if (view.add_focus && ready) {
        frame.focus().set_focus_id(address_id);
        view.add_focus = false;
    }

    const engine::ui::text_input_result typed = frame.text_fields().text_input(
        address_id, row.control, view.add_address, 63, false, alpha);

    if (typed.changed) {
        view.add_error.clear();
    }

    lobby_dialogs_local::draw_add_error(
        frame, view,
        {
            .x = content.x,
            .y = row.control.bottom() + field_gap,
            .w = content.w,
            .h = error_height,
        },
        alpha);

    const rect footer{
        .x = content.x,
        .y = content.bottom() - theme::modal_footer_height,
        .w = content.w,
        .h = theme::modal_footer_height,
    };

    dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonAdd),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = true, .confirm_enabled = true, .opacity = alpha},
        widget_key("server-add-confirm"), widget_key("server-add-cancel"));

    if (!ready) {
        return;
    }

    if (typed.submitted) {
        action = dialog_action::Confirm;
    }

    if (screen_helpers::consume_escape(frame)) {
        action = dialog_action::Cancel;
    }

    if (action == dialog_action::Cancel) {
        view.add_modal.sync(false);
    } else if (action == dialog_action::Confirm) {
        lobby_dialogs_local::submit_address(game, view);
    }
}

void ui::lobby_host::draw_server_delete_dialog(frame &frame, float opacity,
                                               bool interactive) const {
    core::game &game = owner();
    join_state &view = *game.join_view();

    const card_dialog_action action = cards_helpers::draw_delete_modal(
        frame, opacity, interactive, view.delete_text);

    if (action == card_dialog_action::None) {
        return;
    }

    view.delete_modal.sync(false);

    if (action != card_dialog_action::Confirm) {
        return;
    }

    game.remove_saved_server(view.delete_index);

    const std::size_t count = game.settings().lobby_servers.size();

    if (count == 0) {
        view.selected = 0;
    } else if (view.selected >= count) {
        view.selected = count - 1;
    }
}
} // namespace manotete::game::ui
