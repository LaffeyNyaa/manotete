#include "manotete/game/ui/new_game_roles.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_roles_internal_types.h"
#include "manotete/game/ui/role_modal_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

float role_panel_height(std::size_t rows) {
    const float rows_height = rows == 0
                                  ? role_empty_height
                                  : static_cast<float>(rows) * role_row_pitch;

    return dialog_content_top + role_first_gap + role_header_height +
           rows_height + footer_gap + theme::modal_footer_height +
           dialog_padding + theme::stroke;
}
} // namespace

void ui::lobby_host::prune_missing_roles() const {
    core::game &game = owner();

    std::erase_if(game.lobby().state().prepared_roles,
                  [&game](const core::host_role &entry) {
                      return detail::role_modal_page::find_character(
                                 game, entry.character_id) == nullptr;
                  });
}

void ui::lobby_host::open_role_modal(new_game_state &state) const {
    core::game &game = owner();

    game.lobby().state().prepared_snapshot =
        game.lobby().state().prepared_roles;

    state.role_list_cancelled = false;
    state.role_add_open = false;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    state.role_add_modal.reset();
    state.role_list_modal.reset();
    state.role_list_modal.sync(true);
    game.lobby().state().role_list_open = true;
}

void new_game_roles_helpers::close_role_add_modal(new_game_state &state) {
    if (!state.role_add_open) {
        return;
    }

    detail::role_modal_page::begin_close_role_add_modal(state);
}

void lobby_host::draw_role_modal(frame &frame, new_game_state &state) const {
    core::game &game = owner();
    screen_helpers::advance_fade(frame, state.role_list_modal);

    if (!game.lobby().state().role_list_open) {
        state.role_list_modal.reset();
        return;
    }

    const float opacity = state.role_list_modal.alpha();
    const bool ready = state.role_list_modal.revealed();

    if (opacity <= 0.0F) {
        if (state.role_list_modal.target <= 0.0F) {
            detail::role_modal_page::release_role_list_modal(game, state);
        }

        return;
    }

    frame.deferred().queue_popup([&frame, &game, &state, opacity, ready, this] {
        const std::vector<core::host_role> &roles =
            game.lobby().state().prepared_roles;

        if (!game.lobby().state().role_list_open) {
            frame.scrolling().scroll_reset(widget_key("role-list-scroll"));
        }

        // The add dialog draws above this one, so the list must not take the
        // clicks meant for it.
        const dialog_window shell(frame,
                                  {
                                      .width = role_panel_width,
                                      .height = role_panel_height(roles.size()),
                                      .margin = page_padding_y,
                                  },
                                  i18n::tr(i18n::key::roleListTitle), opacity,
                                  ready && !state.role_add_open);

        const rect content = shell.content();
        const float header_top = content.y + role_first_gap;
        const float rows_top = header_top + role_header_height;

        const float rows_height =
            roles.empty() ? role_empty_height
                          : static_cast<float>(roles.size()) * role_row_pitch;

        const float footer_top = content.bottom() - theme::modal_footer_height;

        const rect list_view{
            .x = content.x,
            .y = rows_top,
            .w = content.w,
            .h = std::max(0.0F, footer_top - footer_gap - rows_top),
        };

        const float list_width =
            engine::ui::widget_detail::scroll_content_width(list_view,
                                                            rows_height);

        const role_modal_boxes boxes{
            .content = content,
            .list_view = list_view,
            .rows_top = rows_top,
            .rows_height = rows_height,
            .footer_top = footer_top,
            .name_width = (list_width - role_action_width) * 0.5F,
            .list_width = list_width,
        };

        detail::role_modal_page::draw_role_list_header(
            frame, game, state, content, header_top, boxes.name_width, opacity);

        detail::role_modal_page::apply_role_modal_result(
            game, ready, draw_role_modal_rows(frame, state, boxes),
            draw_role_modal_footer(frame, boxes, opacity));
    });
}

std::optional<std::size_t>
lobby_host::draw_role_modal_rows(frame &frame, new_game_state &state,
                                 const role_modal_boxes &boxes) const {
    core::game &game = owner();

    const std::vector<core::host_role> &roles =
        game.lobby().state().prepared_roles;

    const float opacity = state.role_list_modal.alpha();
    std::optional<std::size_t> removed;

    const float offset = frame.scrolling().scroll_area(
        widget_key("role-list-scroll"), boxes.list_view, boxes.rows_height);

    if (roles.empty()) {
        screen_helpers::field_label(frame,
                                    {
                                        .x = boxes.content.x,
                                        .y = boxes.rows_top - offset,
                                        .w = boxes.list_width,
                                        .h = role_empty_height,
                                    },
                                    i18n::tr(i18n::key::roleListEmpty),
                                    opacity);
    } else {
        for (std::size_t index = 0; index < roles.size(); ++index) {
            const role_row_layout layout{
                .name_width = boxes.name_width,
                .rows_top = boxes.rows_top - offset,
                .width = boxes.list_width,
                .opacity = opacity,
            };

            if (detail::role_modal_page::draw_role_row(
                    game, frame, boxes.content, layout, index)) {
                removed = index;
            }
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("role-list-scroll"), boxes.list_view,
        {.content_height = boxes.rows_height, .offset = offset}, opacity);

    return removed;
}

dialog_action lobby_host::draw_role_modal_footer(frame &frame,
                                                 const role_modal_boxes &boxes,
                                                 float opacity) {
    const rect footer{
        .x = boxes.content.x,
        .y = boxes.footer_top,
        .w = boxes.content.w,
        .h = theme::modal_footer_height,
    };

    return form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = i18n::tr(i18n::key::commonOk),
            .cancel = i18n::tr(i18n::key::commonCancel),
        },
        {
            .confirm_primary = false,
            .confirm_enabled = true,
            .opacity = opacity,
        },
        widget_key("role-confirm"), widget_key("role-cancel"));
}

void new_game_roles_helpers::draw_role_add_modal(frame &frame, core::game &game,
                                                 new_game_state &state) {
    screen_helpers::advance_fade(frame, state.role_add_modal);

    if (!state.role_add_open) {
        state.role_add_modal.reset();
        return;
    }

    const float opacity = state.role_add_modal.alpha();
    const bool ready = state.role_add_modal.revealed();

    if (opacity <= 0.0F) {
        if (state.role_add_modal.target <= 0.0F) {
            detail::role_modal_page::release_role_add_modal(state);
        }

        return;
    }

    frame.deferred().queue_popup([&frame, &game, &state, opacity, ready] {
        detail::role_modal_page::draw_role_add_popup(frame, game, state,
                                                     opacity, ready);
    });
}

/// Cancels the role list modal, restoring the prepared snapshot if the form is
/// gone.
void ui::lobby_host::cancel_role_modal() const {
    core::game &game = owner();
    core::lobby_state &lobby = game.lobby().state();

    if (!lobby.role_list_open) {
        return;
    }

    new_game_state *state = game.new_view();

    if (state == nullptr) {
        lobby.prepared_roles = lobby.prepared_snapshot;
        lobby.role_list_open = false;
        return;
    }

    if (state->role_list_modal.target <= 0.0F) {
        return;
    }

    state->role_list_cancelled = true;
    detail::role_modal_page::begin_close_role_add_modal(*state);
    state->role_list_modal.sync(false);
}

/// Confirms the role list modal and persists the resulting lobby settings.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void ui::lobby_host::confirm_role_modal() const {
    core::game &game = owner();
    core::lobby_state &lobby = game.lobby().state();

    if (!lobby.role_list_open) {
        return;
    }

    if (new_game_state *state = game.new_view(); state != nullptr) {
        detail::role_modal_page::begin_close_role_add_modal(*state);
        state->role_list_modal.sync(false);
    } else {
        lobby.role_list_open = false;
    }

    game.save_settings();
}
} // namespace manotete::game::ui
