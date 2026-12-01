#include "new_game_shared.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screens.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::button_style;
using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

constexpr float role_panel_width = 560.0f;
constexpr float role_add_width = 460.0f;
constexpr float role_header_height = 36.0f;
constexpr float role_row_height = 32.0f;
constexpr float role_row_pitch = 40.0f;
constexpr float role_empty_height = 29.0f;
constexpr float role_action_width = 76.0f;
constexpr float role_drop_width = 32.0f;
constexpr float role_drop_height = 26.0f;
constexpr float footer_gap = 16.0f;
constexpr float buttons_gap = 8.0f;
constexpr float role_first_gap = 8.0f;

const data::character *find_character(core::state &game, std::string_view id) {
    for (const data::character &entry : game.data->characters()) {
        if (entry.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

std::vector<std::size_t> role_candidates(core::state &game) {
    std::vector<std::size_t> candidates;
    const std::vector<data::character> &characters = game.data->characters();

    for (std::size_t index = 0; index < characters.size(); ++index) {
        bool listed = false;

        for (const core::host_role &entry : game.lobby.prepared_roles) {
            if (entry.character_id == characters[index].id) {
                listed = true;
                break;
            }
        }

        if (!listed) {
            candidates.push_back(index);
        }
    }

    return candidates;
}

float role_panel_height(std::size_t rows) {
    const float rows_height = rows == 0
                                  ? role_empty_height
                                  : static_cast<float>(rows) * role_row_pitch;

    return dialog_content_top + role_first_gap + role_header_height +
           rows_height + footer_gap + footer_height + dialog_padding +
           theme::stroke;
}

/** Whether a role window shows fully; a window that is still fading in or
    already fading out takes no input. */
bool settled(const fade &value) {
    return value.current >= 1.0f && value.target >= 1.0f;
}

void reset_fade(fade &value) {
    value.current = 0.0f;
    value.target = 0.0f;
}

void begin_close_role_add_modal(new_game_state &state) {
    state.role_add_dropdown_open = false;
    state.role_add_modal.target = 0.0f;
}

void release_role_add_modal(new_game_state &state) {
    state.role_add_open = false;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    reset_fade(state.role_add_modal);
}

void release_role_list_modal(core::state &game, new_game_state &state) {
    if (state.role_list_cancelled) {
        game.lobby.prepared_roles = game.lobby.prepared_snapshot;
        state.role_list_cancelled = false;
    }

    game.lobby.role_list_open = false;

    reset_fade(state.role_list_modal);
    release_role_add_modal(state);
}

enum class footer_action { None, Confirm, Cancel };

footer_action draw_footer_buttons(frame_state &frame, const rect &area,
                                  std::string_view name,
                                  std::string_view confirm,
                                  std::string_view cancel, bool confirm_primary,
                                  bool confirm_enabled, float opacity) {
    const float width = (area.w - buttons_gap) * 0.5f;
    const std::string confirm_name = std::string(name) + "-confirm";
    const std::string cancel_name = std::string(name) + "-cancel";

    button_style style;
    style.primary = confirm_primary;
    style.disabled = !confirm_enabled;
    style.alpha = opacity;

    if (engine::ui::button(frame, widget_key(confirm_name),
                           {area.x, area.y, width, area.h}, confirm, style)) {
        return footer_action::Confirm;
    }

    button_style cancel_style;
    cancel_style.alpha = opacity;

    if (engine::ui::button(
            frame, widget_key(cancel_name),
            {area.x + width + buttons_gap, area.y, width, area.h}, cancel,

            cancel_style)) {
        return footer_action::Cancel;
    }

    return footer_action::None;
}

} // namespace

void prune_missing_roles(core::state &game) {
    std::vector<core::host_role> kept;
    kept.reserve(game.lobby.prepared_roles.size());

    for (const core::host_role &entry : game.lobby.prepared_roles) {
        if (find_character(game, entry.character_id) != nullptr) {
            kept.push_back(entry);
        }
    }

    if (kept.size() != game.lobby.prepared_roles.size()) {
        game.lobby.prepared_roles = std::move(kept);
    }
}

void open_role_modal(core::state &game, new_game_state &state) {
    game.lobby.prepared_snapshot = game.lobby.prepared_roles;
    state.role_list_cancelled = false;
    state.role_add_open = false;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    reset_fade(state.role_add_modal);
    state.role_list_modal.current = 0.0f;
    state.role_list_modal.target = 1.0f;
    game.lobby.role_list_open = true;
}

void close_role_add_modal(new_game_state &state) {
    if (!state.role_add_open) {
        return;
    }

    begin_close_role_add_modal(state);
}

void draw_role_modal(frame_state &frame, core::state &game,
                     new_game_state &state) {
    advance_fade(frame, state.role_list_modal);

    if (!game.lobby.role_list_open) {
        reset_fade(state.role_list_modal);

        return;
    }

    const float opacity = std::clamp(state.role_list_modal.current, 0.0f, 1.0f);

    const bool ready = settled(state.role_list_modal);

    if (opacity <= 0.0f) {
        if (state.role_list_modal.target <= 0.0f) {
            release_role_list_modal(game, state);
        }

        return;
    }

    frame.popups.push_back([&frame, &game, &state, opacity, ready] {
        // The add dialog draws above this one, so the list must not take the
        // clicks meant for it.
        std::optional<input_block> blocked;

        if (!ready || state.role_add_open) {
            blocked.emplace(frame);
        }

        const std::vector<core::host_role> &roles = game.lobby.prepared_roles;
        const float height = role_panel_height(roles.size());

        engine::ui::modal_backdrop(frame, opacity);

        const rect panel{std::round((frame.dp_width - role_panel_width) * 0.5f),
                         std::round((frame.dp_height - height) * 0.5f),
                         role_panel_width, height};

        const rect content = dialog_panel(
            frame, panel, i18n::tr(i18n::key::roleListTitle), opacity);

        const float header_top = content.y + role_first_gap;
        const float name_width = (content.w - role_action_width) * 0.5f;

        frame.text->draw(
            *frame.draw, i18n::tr(i18n::key::roleListCharacter),
            {content.x, header_top, name_width, role_header_height},

            make_text_style(label_size, theme::secondary.scaled_alpha(opacity),
                            text_align::Left, role_header_height));

        frame.text->draw(
            *frame.draw, i18n::tr(i18n::key::roleListUnique),

            {content.x + name_width, header_top, name_width,
             role_header_height},

            make_text_style(label_size, theme::secondary.scaled_alpha(opacity),
                            text_align::Center, role_header_height));

        const text_style add_text =
            make_text_style(small_button_size, theme::body_text,
                            text_align::Center, role_header_height);

        const float add_width =
            frame.text->measure(i18n::tr(i18n::key::commonAdd), add_text) +
            (wide_button_padding + theme::stroke) * 2.0f;

        button_style add_style;
        add_style.disabled = role_candidates(game).empty();
        add_style.font_size = small_button_size;
        add_style.alpha = opacity;

        if (engine::ui::button(frame, widget_key("role-add"),

                               {content.right() - add_width, header_top,
                                add_width, role_header_height},

                               i18n::tr(i18n::key::commonAdd), add_style)) {
            state.role_add_open = true;
            state.role_add_index = 0;
            state.role_add_dropdown_open = false;
            state.role_add_modal.current = 0.0f;
            state.role_add_modal.target = 1.0f;
        }

        const float rows_top = header_top + role_header_height;
        std::size_t removed = SIZE_MAX;

        if (roles.empty()) {
            field_label(frame,
                        {content.x, rows_top, content.w, role_empty_height},

                        i18n::tr(i18n::key::roleListEmpty), opacity);
        } else {
            for (std::size_t index = 0; index < roles.size(); ++index) {
                const rect row{content.x,
                               rows_top + role_first_gap +
                                   role_row_pitch * static_cast<float>(index),
                               content.w, role_row_height};

                const data::character *character =
                    find_character(game, roles[index].character_id);

                if (frame.hot(row)) {
                    frame.draw->fill(
                        row, theme::control_hover.scaled_alpha(opacity));
                }

                if (character != nullptr) {
                    const color tint{character->color[0], character->color[1],
                                     character->color[2], 255};

                    frame.text->draw(
                        *frame.draw, character->name,
                        {row.x, row.y, name_width, role_row_height},

                        make_text_style(label_size, tint.scaled_alpha(opacity),
                                        text_align::Left, role_row_height));
                }

                const rect unique_box{
                    content.x + name_width +
                        (name_width - checkbox_size) * 0.5f,
                    row.y + (role_row_height - checkbox_size) * 0.5f,
                    checkbox_size, checkbox_size};

                const bool unique = engine::ui::checkbox(
                    frame, widget_key("role-unique", index), unique_box,
                    roles[index].unique, true, opacity);

                if (unique != roles[index].unique) {
                    game.lobby.prepared_roles[index].unique = unique;
                }

                button_style drop_style;
                drop_style.primary = true;
                drop_style.font_size = small_button_size;
                drop_style.alpha = opacity;

                if (engine::ui::button(
                        frame, widget_key("role-drop", index),

                        {content.right() - role_drop_width,
                         row.y + (role_row_height - role_drop_height) * 0.5f,
                         role_drop_width, role_drop_height},

                        "\xC3\x97", drop_style)) {
                    removed = index;
                }
            }
        }

        const float rows_height =
            roles.empty() ? role_empty_height
                          : static_cast<float>(roles.size()) * role_row_pitch;

        const rect footer{content.x, rows_top + rows_height + footer_gap,
                          content.w, footer_height};

        const footer_action action = draw_footer_buttons(
            frame, footer, "role", i18n::tr(i18n::key::commonOk),
            i18n::tr(i18n::key::commonCancel), false, true, opacity);

        if (removed != SIZE_MAX) {
            game.lobby.prepared_roles.erase(
                game.lobby.prepared_roles.begin() +
                static_cast<std::ptrdiff_t>(removed));

            return;
        }

        if (!ready) {
            return;
        }

        switch (action) {
        case footer_action::Confirm:
            confirm_role_modal(game);
            break;

        case footer_action::Cancel:
            cancel_role_modal(game);
            break;

        default:
            break;
        }
    });
}

void draw_role_add_modal(frame_state &frame, core::state &game,
                         new_game_state &state) {
    advance_fade(frame, state.role_add_modal);

    if (!state.role_add_open) {
        reset_fade(state.role_add_modal);

        return;
    }

    const float opacity = std::clamp(state.role_add_modal.current, 0.0f, 1.0f);
    const bool ready = settled(state.role_add_modal);

    if (opacity <= 0.0f) {
        if (state.role_add_modal.target <= 0.0f) {
            release_role_add_modal(state);
        }

        return;
    }

    frame.popups.push_back([&frame, &game, &state, opacity, ready] {
        std::optional<input_block> blocked;

        if (!ready) {
            blocked.emplace(frame);
        }

        const std::vector<std::size_t> candidates = role_candidates(game);

        const std::vector<data::character> &characters =
            game.data->characters();

        const float height = dialog_content_top + row_gap +
                             engine::ui::row_height + footer_gap +
                             footer_height + dialog_padding + theme::stroke;

        engine::ui::modal_backdrop(frame, opacity);

        const rect panel{(frame.dp_width - role_add_width) * 0.5f,
                         (frame.dp_height - height) * 0.5f, role_add_width,
                         height};

        const rect content = dialog_panel(
            frame, panel, i18n::tr(i18n::key::roleListAddTitle), opacity);

        const float row_top = content.y + row_gap;
        const row_boxes boxes = split_row(content, row_top);

        field_label(
            frame,
            {boxes.label.x, row_top, boxes.label.w, engine::ui::row_height},

            i18n::tr(i18n::key::roleListCharacter), opacity);

        std::vector<std::string> labels;
        labels.reserve(candidates.size() + 1);
        labels.emplace_back(i18n::tr(i18n::key::roleListPick));

        for (const std::size_t index : candidates) {
            labels.push_back(characters[index].name);
        }

        if (state.role_add_index < 0 ||
            static_cast<std::size_t>(state.role_add_index) >= labels.size()) {
            state.role_add_index = 0;
        }

        engine::ui::dropdown_button(
            frame, widget_key("role-add-choice"), boxes.control,
            labels[static_cast<std::size_t>(state.role_add_index)],
            state.role_add_dropdown_open, true, opacity);

        panel_block covered(frame);

        covered.cover(state.role_add_dropdown_open, boxes.control,
                      labels.size());

        const rect footer{content.x,
                          row_top + engine::ui::row_height + footer_gap,
                          content.w, footer_height};

        const footer_action action = draw_footer_buttons(
            frame, footer, "role-add", i18n::tr(i18n::key::commonAdd),
            i18n::tr(i18n::key::commonCancel), false, state.role_add_index > 0,
            opacity);

        if (ready && action == footer_action::Confirm &&
            state.role_add_index > 0) {
            const std::size_t picked =
                candidates[static_cast<std::size_t>(state.role_add_index - 1)];

            game.lobby.prepared_roles.push_back(
                core::host_role{characters[picked].id, false});

            begin_close_role_add_modal(state);

            return;
        }

        if (ready && action == footer_action::Cancel) {
            begin_close_role_add_modal(state);

            return;
        }

        if (ready) {
            dropdown_animated(frame, widget_key("role-add-choice"),
                              boxes.control, labels, state.role_add_index,
                              state.role_add_dropdown_open, opacity);
        }
    });
}

void cancel_role_modal(core::state &game) {
    if (!game.lobby.role_list_open) {
        return;
    }

    new_game_state *state = game.new_view.get();

    if (state == nullptr) {
        game.lobby.prepared_roles = game.lobby.prepared_snapshot;
        game.lobby.role_list_open = false;

        return;
    }

    if (state->role_list_modal.target <= 0.0f) {
        return;
    }

    state->role_list_cancelled = true;
    begin_close_role_add_modal(*state);
    state->role_list_modal.target = 0.0f;
}

void confirm_role_modal(core::state &game) {
    if (!game.lobby.role_list_open) {
        return;
    }

    if (game.new_view) {
        begin_close_role_add_modal(*game.new_view);
        game.new_view->role_list_modal.target = 0.0f;
    } else {
        game.lobby.role_list_open = false;
    }

    core::save_settings(game);
}

} // namespace mano::game::ui
