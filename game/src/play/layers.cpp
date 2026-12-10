#include "manotete/game/play/layers.h"

#include <array>

namespace manotete::game::play {

constexpr std::array<play_layer_rule, 18> play_layer_rules{{
    {&ui::play_state::history_open, &ui::play_state::history,
     play_layer_kind::Panel},

    {&ui::play_state::characters_open, &ui::play_state::characters,
     play_layer_kind::Panel},

    {&ui::play_state::server_open, &ui::play_state::server,
     play_layer_kind::Panel},

    {&ui::play_state::admin_open, &ui::play_state::admin,
     play_layer_kind::Panel},

    {&ui::play_state::admin_modal_open, &ui::play_state::admin_login,
     play_layer_kind::Modal},

    {&ui::play_state::kick_modal_open, &ui::play_state::kick,
     play_layer_kind::Modal},

    {&ui::play_state::bots_open, &ui::play_state::bots, play_layer_kind::Modal},

    {&ui::play_state::bots_add_open, &ui::play_state::bots_add,
     play_layer_kind::Modal},

    {&ui::play_state::broadcast_modal_open, &ui::play_state::broadcast,
     play_layer_kind::Modal},

    {&ui::play_state::script_open, &ui::play_state::script,
     play_layer_kind::Panel},

    {&ui::play_state::script_add_open, &ui::play_state::script_add,
     play_layer_kind::Panel},

    {&ui::play_state::script_delete_open, &ui::play_state::script_delete,
     play_layer_kind::Panel},

    {&ui::play_state::move_menu_open, &ui::play_state::menus,
     play_layer_kind::Menu},

    {&ui::play_state::stand_menu_open, &ui::play_state::menus,
     play_layer_kind::Menu},

    {&ui::play_state::expression_menu_open, &ui::play_state::menus,
     play_layer_kind::Menu},

    {&ui::play_state::tone_menu_open, &ui::play_state::menus,
     play_layer_kind::Menu},

    {&ui::play_state::preset_menu_open, &ui::play_state::menus,
     play_layer_kind::Menu},

    {&ui::play_state::teleport_menu_open, &ui::play_state::menus,
     play_layer_kind::Menu},
}};

bool play_layer_open(const ui::play_state &state, const play_layer_rule &rule) {
    return state.*(rule.open);
}

bool play_layer_visible(const ui::play_state &state,
                        const play_layer_rule &rule) {
    return state.*(rule.open) || (state.*(rule.visibility)).current > 0.0f;
}

bool any_play_layer_open(const ui::play_state &state) {
    for (const play_layer_rule &rule : play_layer_rules) {
        if (play_layer_open(state, rule)) {
            return true;
        }
    }

    return false;
}

bool any_play_layer_open(const ui::play_state &state, play_layer_kind kind) {
    for (const play_layer_rule &rule : play_layer_rules) {
        if (rule.kind == kind && play_layer_open(state, rule)) {
            return true;
        }
    }

    return false;
}

bool any_play_layer_visible(const ui::play_state &state) {
    for (const play_layer_rule &rule : play_layer_rules) {
        if (play_layer_visible(state, rule)) {
            return true;
        }
    }

    return false;
}

} // namespace manotete::game::play
