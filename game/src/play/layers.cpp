#include "manotete/game/play/layers.h"

#include <algorithm>
#include <array>

namespace manotete::game::play {
constexpr std::array<play_layer_rule, 18> play_layer_rules{
    {
        {
            .open = &ui::play_state::history_open,
            .visibility = &ui::play_state::history,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::characters_open,
            .visibility = &ui::play_state::characters,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::server_open,
            .visibility = &ui::play_state::server,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::admin_open,
            .visibility = &ui::play_state::admin,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::admin_modal_open,
            .visibility = &ui::play_state::admin_login,
            .kind = play_layer_kind::Modal,
        },

        {
            .open = &ui::play_state::kick_modal_open,
            .visibility = &ui::play_state::kick,
            .kind = play_layer_kind::Modal,
        },

        {
            .open = &ui::play_state::bots_open,
            .visibility = &ui::play_state::bots,
            .kind = play_layer_kind::Modal,
        },

        {
            .open = &ui::play_state::bots_add_open,
            .visibility = &ui::play_state::bots_add,
            .kind = play_layer_kind::Modal,
        },

        {
            .open = &ui::play_state::broadcast_modal_open,
            .visibility = &ui::play_state::broadcast,
            .kind = play_layer_kind::Modal,
        },

        {
            .open = &ui::play_state::script_open,
            .visibility = &ui::play_state::script,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::script_add_open,
            .visibility = &ui::play_state::script_add,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::script_delete_open,
            .visibility = &ui::play_state::script_delete,
            .kind = play_layer_kind::Panel,
        },

        {
            .open = &ui::play_state::move_menu_open,
            .visibility = &ui::play_state::menus,
            .kind = play_layer_kind::Menu,
        },

        {
            .open = &ui::play_state::stand_menu_open,
            .visibility = &ui::play_state::menus,
            .kind = play_layer_kind::Menu,
        },

        {
            .open = &ui::play_state::expression_menu_open,
            .visibility = &ui::play_state::menus,
            .kind = play_layer_kind::Menu,
        },

        {
            .open = &ui::play_state::tone_menu_open,
            .visibility = &ui::play_state::menus,
            .kind = play_layer_kind::Menu,
        },

        {
            .open = &ui::play_state::preset_menu_open,
            .visibility = &ui::play_state::menus,
            .kind = play_layer_kind::Menu,
        },

        {
            .open = &ui::play_state::teleport_menu_open,
            .visibility = &ui::play_state::menus,
            .kind = play_layer_kind::Menu,
        },
    },
};

bool play_layer_open(const ui::play_state &state, const play_layer_rule &rule) {
    return state.*rule.open;
}

bool play_layer_visible(const ui::play_state &state,
                        const play_layer_rule &rule) {
    return state.*rule.open || (state.*rule.visibility).current > 0.0f;
}

bool any_play_layer_open(const ui::play_state &state) {
    return std::ranges::any_of(play_layer_rules,
                               [&state](const play_layer_rule &rule) {
                                   return play_layer_open(state, rule);
                               });
}

bool any_play_layer_open(const ui::play_state &state, play_layer_kind kind) {
    return std::ranges::any_of(
        play_layer_rules, [&state, kind](const play_layer_rule &rule) {
            return rule.kind == kind && play_layer_open(state, rule);
        });
}

bool any_play_layer_visible(const ui::play_state &state) {
    return std::ranges::any_of(play_layer_rules,
                               [&state](const play_layer_rule &rule) {
                                   return play_layer_visible(state, rule);
                               });
}
} // namespace manotete::game::play
