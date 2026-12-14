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
#include "manotete/game/core/state.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
namespace theme = engine::ui::theme;

constexpr float dialog_width = 460.0f;
constexpr float field_gap = 10.0f;
constexpr float error_height = 22.0f;
constexpr float footer_gap = 16.0f;

float address_dialog_height() {
    return dialog_content_top + row_gap + engine::ui::row_height + field_gap +
           error_height + footer_gap + theme::modal_footer_height +
           dialog_padding + theme::stroke;
}

void draw_add_error(frame_state &frame, const join_state &view, const rect &box,
                    float opacity) {
    const bool error = !view.add_error.empty();

    const std::string_view text =
        error ? std::string_view(view.add_error)
              : engine::i18n::tr(engine::i18n::key::serverAddressHint);

    label(frame, box, text, theme::small_size,
          (error ? theme::error : theme::secondary).scaled_alpha(opacity));
}

void submit_address(core::state &game, join_state &view) {
    switch (net::add_saved_server(game, view.add_address)) {
    case net::server_edit::Ok:
        view.add_modal.target = 0.0f;

        if (!game.settings.lobby_servers.empty()) {
            view.selected = game.settings.lobby_servers.size() - 1;
        }

        net::refresh_saved_servers(game);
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

void draw_server_add_dialog(core::state &game, frame_state &frame,
                            float opacity, bool interactive) {
    join_state &view = *game.join_view;

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0f;

    const float height = address_dialog_height();

    const auto dp_width = static_cast<float>(frame.dp_width);
    const auto dp_height = static_cast<float>(frame.dp_height);

    const rect box{
        .x = (dp_width - dialog_width) * 0.5f,
        .y = (dp_height - height) * 0.5f,
        .w = dialog_width,
        .h = height,
    };

    const engine::ui::modal_scope guard{frame, alpha, !ready};

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::serverAddTitle), alpha);

    const row_boxes row = split_row(content, content.y + row_gap);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::labelAddress), alpha);

    const widget_id address_id = widget_key("server-add-address");

    if (view.add_focus && ready) {
        frame.focus_id = address_id;
        view.add_focus = false;
    }

    const engine::ui::text_input_result typed = engine::ui::text_input(
        frame, address_id, row.control, view.add_address, 63, false, alpha);

    if (typed.changed) {
        view.add_error.clear();
    }

    draw_add_error(frame, view,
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

    dialog_action action = dialog_footer(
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

    if (consume_escape(frame)) {
        action = dialog_action::Cancel;
    }

    if (action == dialog_action::Cancel) {
        view.add_modal.target = 0.0f;
    } else if (action == dialog_action::Confirm) {
        submit_address(game, view);
    }
}

void draw_server_delete_dialog(core::state &game, frame_state &frame,
                               float opacity, bool interactive) {
    join_state &view = *game.join_view;

    const card_dialog_action action =
        draw_delete_modal(frame, opacity, interactive, view.delete_text);

    if (action == card_dialog_action::None) {
        return;
    }

    view.delete_modal.target = 0.0f;

    if (action != card_dialog_action::Confirm) {
        return;
    }

    net::remove_saved_server(game, view.delete_index);

    const std::size_t count = game.settings.lobby_servers.size();

    if (count == 0) {
        view.selected = 0;
    } else if (view.selected >= count) {
        view.selected = count - 1;
    }
}
} // namespace manotete::game::ui
