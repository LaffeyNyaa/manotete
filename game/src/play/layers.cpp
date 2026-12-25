#include "manotete/game/play/layers.h"

#include <algorithm>
#include <array>
#include <ranges>

namespace manotete::game::play {
constexpr std::array<play_layer_rule, 22> play_layer_rules{
    {
        {
            .open = &ui::play_view::history_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::history),
            .close = &ui::play_view::close_history_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::characters_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::characters),
            .close = &ui::play_view::close_characters_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::server_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::server),
            .close = &ui::play_view::close_server_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::admin_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::admin),
            .close = &ui::play_view::close_admin_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::admin_modal_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::admin_login),
            .close = &ui::play_view::close_admin_modal_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::kick_modal_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::kick),
            .close = &ui::play_view::close_kick_modal_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::bots_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::bots),
            .close = &ui::play_view::close_bots_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::bots_add_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::bots_add),
            .close = &ui::play_view::close_bots_add_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::broadcast_modal_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::broadcast),
            .close = &ui::play_view::close_broadcast_modal_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::script_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::script),
            .close = &ui::play_view::close_script_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::script_add_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::script_add),
            .close = &ui::play_view::close_script_add_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::script_delete_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::script_delete),
            .close = &ui::play_view::close_script_delete_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::items_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::items_panel),
            .close = &ui::play_view::close_items_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::items_editor_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::items_editor_panel),
            .close = &ui::play_view::close_items_editor_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::items_remove_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::items_remove_panel),
            .close = &ui::play_view::close_items_remove_open,
            .kind = play_layer_kind::Modal,
        },
        {
            .open = &ui::play_view::items_backpack_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::items_backpack_panel),
            .close = &ui::play_view::close_items_backpack_open,
            .kind = play_layer_kind::Panel,
        },
        {
            .open = &ui::play_view::move_menu_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::menus),
            .close = &ui::play_view::close_move_menu_open,
            .kind = play_layer_kind::Menu,
        },
        {
            .open = &ui::play_view::stand_menu_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::menus),
            .close = &ui::play_view::close_stand_menu_open,
            .kind = play_layer_kind::Menu,
        },
        {
            .open = &ui::play_view::expression_menu_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::menus),
            .close = &ui::play_view::close_expression_menu_open,
            .kind = play_layer_kind::Menu,
        },
        {
            .open = &ui::play_view::tone_menu_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::menus),
            .close = &ui::play_view::close_tone_menu_open,
            .kind = play_layer_kind::Menu,
        },
        {
            .open = &ui::play_view::preset_menu_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::menus),
            .close = &ui::play_view::close_preset_menu_open,
            .kind = play_layer_kind::Menu,
        },
        {
            .open = &ui::play_view::teleport_menu_open,
            .visibility =
                static_cast<const ui::fade &(ui::play_view::*)() const>(
                    &ui::play_view::menus),
            .close = &ui::play_view::close_teleport_menu_open,
            .kind = play_layer_kind::Menu,
        },
    },
};

bool play_layer_open(const ui::play_view &state, const play_layer_rule &rule) {
    return (state.*rule.open)();
}

bool play_layer_visible(const ui::play_view &state,
                        const play_layer_rule &rule) {
    return (state.*rule.open)() || (state.*rule.visibility)().visible();
}

bool any_play_layer_open(const ui::play_view &state) {
    return std::ranges::any_of(play_layer_rules,
                               [&state](const play_layer_rule &rule) {
                                   return play_layer_open(state, rule);
                               });
}

bool any_play_layer_open(const ui::play_view &state, play_layer_kind kind) {
    return std::ranges::any_of(
        play_layer_rules, [&state, kind](const play_layer_rule &rule) {
            return rule.kind == kind && play_layer_open(state, rule);
        });
}

bool any_play_layer_visible(const ui::play_view &state) {
    return std::ranges::any_of(play_layer_rules,
                               [&state](const play_layer_rule &rule) {
                                   return play_layer_visible(state, rule);
                               });
}
} // namespace manotete::game::play
