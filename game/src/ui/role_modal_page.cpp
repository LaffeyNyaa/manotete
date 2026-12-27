#include "manotete/game/ui/role_modal_page.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::button_style;
using engine::ui::color;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

namespace {
bool listed_role(const core::game &game, std::string_view id) {
    return std::ranges::any_of(game.lobby().state().prepared_roles,
                               [id](const core::host_role &entry) {
                                   return entry.character_id == id;
                               });
}

bool has_role_candidate(const core::game &game) {
    return std::ranges::any_of(game.data()->characters(),
                               [&game](const data::character &character) {
                                   return !listed_role(game, character.id);
                               });
}
} // namespace

const data::character *role_modal_page::find_character(core::game &game,
                                                       std::string_view id) {
    for (const data::character &entry : game.data()->characters()) {
        if (entry.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

std::vector<std::size_t> role_modal_page::role_candidates(core::game &game) {
    std::vector<std::size_t> candidates;
    const std::vector<data::character> &characters = game.data()->characters();

    candidates.reserve(characters.size());

    std::ranges::copy_if(std::views::iota(std::size_t{0}, characters.size()),
                         std::back_inserter(candidates),
                         [&game, &characters](std::size_t index) {
                             return !listed_role(game, characters.at(index).id);
                         });

    return candidates;
}

void role_modal_page::begin_close_role_add_modal(new_game_state &state) {
    state.role_add_dropdown_open = false;
    state.role_add_modal.sync(false);
}

void role_modal_page::release_role_add_modal(new_game_state &state) {
    state.role_add_open = false;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    state.role_add_modal.reset();
}

void role_modal_page::release_role_list_modal(core::game &game,
                                              new_game_state &state) {
    if (state.role_list_cancelled) {
        game.lobby().state().prepared_roles =
            game.lobby().state().prepared_snapshot;

        state.role_list_cancelled = false;
    }

    game.lobby().state().role_list_open = false;

    state.role_list_modal.reset();
    role_modal_page::release_role_add_modal(state);
}

/// Opens the add-role dialog fresh on the first candidate.
/// @param state Mutable state updated during the call.
void role_modal_page::open_role_add(new_game_state &state) {
    state.role_add_open = true;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    state.role_add_modal.reset();
    state.role_add_modal.sync(true);
}

/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param content Inner content rectangle, excluding panel padding.
/// @param layout Precomputed boxes and metrics for this frame.
/// @param index Zero-based index into the surrounding list.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool role_modal_page::draw_role_row(
    core::game &game, frame &frame, const rect &content,
    const role_modal_page::role_row_layout &layout, std::size_t index) {
    const std::vector<core::host_role> &roles =
        game.lobby().state().prepared_roles;

    const float opacity = layout.opacity;
    const float name_width = layout.name_width;

    const rect row{
        .x = content.x,
        .y = layout.rows_top + role_modal_page::role_first_gap +
             (role_modal_page::role_row_pitch * static_cast<float>(index)),
        .w = layout.width,
        .h = role_modal_page::role_row_height,
    };

    // The role row lights as a band though no widget owns the whole row, so the
    // share eases on its own state slot like every other lit band.
    engine::ui::widget_state &band = frame.state(widget_key("role-row", index));

    frame.approach(band.hover, engine::ui::glide{
                                   .target = frame.hot(row) ? 1.0F : 0.0F,
                                   .speed = engine::ui::hover_speed,
                               });

    if (band.hover > 0.004F) {
        frame.surfaces().draw().fill(
            row, theme::control_hover.scaled_alpha(opacity * band.hover));
    }

    const data::character *character =
        role_modal_page::find_character(game, roles.at(index).character_id);

    if (character != nullptr) {
        const color tint{
            .r = character->color.at(0),
            .g = character->color.at(1),
            .b = character->color.at(2),
            .a = 255,
        };

        frame.surfaces().text().draw(
            frame.surfaces().draw(), character->name,
            {
                .x = row.x,
                .y = row.y,
                .w = name_width,
                .h = role_modal_page::role_row_height,
            },
            engine::ui::make_text_style(
                theme::small_size, tint.scaled_alpha(opacity), text_align::Left,
                role_modal_page::role_row_height));
    }

    const rect unique_box{
        .x = content.x + name_width + ((name_width - checkbox_size) * 0.5F),
        .y =
            row.y + ((role_modal_page::role_row_height - checkbox_size) * 0.5F),
        .w = checkbox_size,
        .h = checkbox_size,
    };

    const bool unique =
        frame.buttons().checkbox(widget_key("role-unique", index), unique_box,
                                 roles.at(index).unique, true, opacity);

    if (unique != roles.at(index).unique) {
        game.lobby().state().prepared_roles.at(index).unique = unique;
    }

    button_style drop_style;
    drop_style.primary = true;
    drop_style.font_size = theme::small_size;
    drop_style.alpha = opacity;

    return frame.buttons().button(
        widget_key("role-drop", index),
        {
            .x = row.right() - role_modal_page::role_drop_width,
            .y = row.y + ((role_modal_page::role_row_height -
                           role_modal_page::role_drop_height) *
                          0.5F),
            .w = role_modal_page::role_drop_width,
            .h = role_modal_page::role_drop_height,
        },
        "\xC3\x97", drop_style);
}

/// Applies the role list result: a removal wins over the footer buttons.
/// @param game Game services supplying state, settings and engine handles.
/// @param ready True when the action is enabled and acknowledged.
/// @param removed Borrowed std::optional<std::size_t> supplied by the caller.
/// @param action Dialog action returned by the modal for the caller to apply.
void role_modal_page::apply_role_modal_result(
    core::game &game, bool ready, std::optional<std::size_t> removed,
    dialog_action action) {
    if (removed.has_value()) {
        game.lobby().state().prepared_roles.erase(
            game.lobby().state().prepared_roles.begin() +
            static_cast<std::ptrdiff_t>(*removed));

        return;
    }

    if (!ready) {
        return;
    }

    switch (action) {
    case dialog_action::Confirm:
        game.lobby_ui().confirm_role_modal();
        break;

    case dialog_action::Cancel:
        game.lobby_ui().cancel_role_modal();
        break;

    default:
        break;
    }
}

/// Draws the role list's column captions and the Add button that opens the
/// add dialog, above the scrolling rows.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param game Game services supplying state, settings and engine handles.
/// @param state Mutable state updated during the call.
/// @param content Inner content rectangle, excluding panel padding.
/// @param header_top Scalar value in header top, in the units of the
/// surrounding layout.
/// @param name_width Scalar value in name width, in the units of the
/// surrounding layout.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void role_modal_page::draw_role_list_header(frame &frame, core::game &game,
                                            new_game_state &state,
                                            const rect &content,
                                            float header_top, float name_width,
                                            float opacity) {
    frame.surfaces().text().draw(
        frame.surfaces().draw(), i18n::tr(i18n::key::roleListCharacter),
        {
            .x = content.x,
            .y = header_top,
            .w = name_width,
            .h = role_modal_page::role_header_height,
        },
        engine::ui::make_text_style(
            theme::small_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, role_modal_page::role_header_height));

    frame.surfaces().text().draw(
        frame.surfaces().draw(), i18n::tr(i18n::key::roleListUnique),
        {
            .x = content.x + name_width,
            .y = header_top,
            .w = name_width,
            .h = role_modal_page::role_header_height,
        },
        engine::ui::make_text_style(
            theme::small_size, theme::secondary.scaled_alpha(opacity),
            text_align::Center, role_modal_page::role_header_height));

    const text_style add_text = engine::ui::make_text_style(
        theme::small_size, theme::body_text, text_align::Center,
        role_modal_page::role_header_height);

    const float add_width = frame.surfaces().text().measure(
                                i18n::tr(i18n::key::commonAdd), add_text) +
                            ((wide_button_padding + theme::stroke) * 2.0F);

    button_style add_style;
    add_style.disabled = !has_role_candidate(game);
    add_style.font_size = theme::small_size;
    add_style.alpha = opacity;

    if (frame.buttons().button(widget_key("role-add"),
                               {
                                   .x = content.right() - add_width,
                                   .y = header_top,
                                   .w = add_width,
                                   .h = role_modal_page::role_header_height,
                               },
                               i18n::tr(i18n::key::commonAdd), add_style)) {
        role_modal_page::open_role_add(state);
    }
}

bool role_modal_page::draw_role_add_footer(
    frame &frame, core::game &game, new_game_state &state, const rect &content,
    const std::vector<std::size_t> &candidates,
    const std::vector<data::character> &characters,
    const dropdown_state &choice, float opacity, bool ready) {
    const rect footer{
        .x = content.x,
        .y = content.bottom() - theme::modal_footer_height,
        .w = content.w,
        .h = theme::modal_footer_height,
    };

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = i18n::tr(i18n::key::commonAdd),
            .cancel = i18n::tr(i18n::key::commonCancel),
        },
        {
            .confirm_primary = false,
            .confirm_enabled = choice.selected > 0,
            .opacity = opacity,
        },
        widget_key("role-add-confirm"), widget_key("role-add-cancel"));

    if (ready && action == dialog_action::Confirm &&
        choice.selected.has_value() && *choice.selected > 0) {
        const std::size_t picked = candidates.at(*choice.selected - 1);

        game.lobby().state().prepared_roles.push_back(core::host_role{
            .character_id = characters.at(picked).id,
            .unique = false,
        });

        role_modal_page::begin_close_role_add_modal(state);
        return false;
    }

    if (ready && action == dialog_action::Cancel) {
        role_modal_page::begin_close_role_add_modal(state);
        return false;
    }

    return ready;
}

void role_modal_page::draw_role_add_popup(frame &frame, core::game &game,
                                          new_game_state &state, float opacity,
                                          bool ready) {
    const std::vector<std::size_t> candidates =
        role_modal_page::role_candidates(game);

    const std::vector<data::character> &characters = game.data()->characters();

    const float height = dialog_content_top + row_gap + engine::ui::row_height +
                         role_modal_page::footer_gap +
                         theme::modal_footer_height + dialog_padding +
                         theme::stroke;

    const dialog_window shell(frame,
                              {
                                  .width = role_modal_page::role_add_width,
                                  .height = height,
                                  .margin = page_padding_y,
                              },
                              i18n::tr(i18n::key::roleListAddTitle), opacity,
                              ready);

    const rect content = shell.content();
    const float row_top = content.y + row_gap;
    const row_boxes boxes = split_row(content, row_top);

    screen_helpers::field_label(frame,
                                {
                                    .x = boxes.label.x,
                                    .y = row_top,
                                    .w = boxes.label.w,
                                    .h = engine::ui::row_height,
                                },
                                i18n::tr(i18n::key::roleListCharacter),
                                opacity);

    std::vector<std::string> labels;
    labels.reserve(candidates.size() + 1);
    labels.emplace_back(i18n::tr(i18n::key::roleListPick));

    std::ranges::transform(
        candidates, std::back_inserter(labels),
        [&characters](std::size_t index) { return characters.at(index).name; });

    dropdown_state choice{
        .open = state.role_add_dropdown_open,
        .selected = state.role_add_index,
    };

    panel_block covered(frame);
    bool close_requested = false;

    form_helpers::dropdown_field(
        frame, widget_key("role-add-choice"), boxes.control, labels, choice,
        [](int) {}, &covered,
        {
            .shown = {},
            .before_panel =
                [&] {
                    return role_modal_page::draw_role_add_footer(
                        frame, game, state, content, candidates, characters,
                        choice, opacity, ready);
                },
            .enabled = true,
            .opacity = opacity,
        });

    state.role_add_dropdown_open = choice.open;
    state.role_add_index = static_cast<int>(choice.selected.value_or(0));

    if (close_requested) {
        return;
    }
}
} // namespace manotete::game::ui
