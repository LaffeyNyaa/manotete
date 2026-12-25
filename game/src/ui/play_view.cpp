#include "manotete/game/ui/play_view.h"

#include <memory>
#include <string>

#include "manotete/game/core/game.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_bots_view.h"
#include "manotete/game/ui/play_history_view.h"
#include "manotete/game/ui/play_menus.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_stage.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
void play_view::refresh_notices(core::game &game) {
    notices_view().refresh_notices(game);
}

void play_view::close_menus() { menu_view().close(); }

bool play_view::close_layers() {
    bool open = false;

    for (const play::play_layer_rule &rule : play::play_layer_rules) {
        if (rule.kind == play::play_layer_kind::Modal) {
            continue;
        }

        if ((this->*rule.open)()) {
            open = true;
        }

        (this->*rule.close)();
    }

    admin_password().clear();

    return open;
}

bool play_view::close_script_layers() {
    play_view &state = *this;

    if (state.script_add_open() && state.script_dropdown_open()) {
        state.script_dropdown_open() = false;
        return true;
    }

    if (state.script_open() && state.script_teleport_dropdown_open()) {
        state.script_teleport_dropdown_open() = false;
        return true;
    }

    if (state.script_add_open()) {
        state.script_add_open() = false;
        state.script_add_choice().clear();
        state.script_dropdown_open() = false;
        state.script_library_options().reset();
        return true;
    }

    if (state.script_delete_open()) {
        state.script_delete_open() = false;
        return true;
    }

    if (state.script_open()) {
        state.script_open() = false;
        state.script_teleport_dropdown_open() = false;
        return true;
    }

    return false;
}

bool play_view::close_panel_layers(core::game &game) {
    play_view &state = *this;

    if (state.items_backpack_give_open()) {
        state.close_items_backpack_give_open();
        return true;
    }

    if (state.items_backpack_open()) {
        state.close_items_backpack_open();
        return true;
    }

    if (state.bots_add_open()) {
        state.bots_add_open() = false;
        return true;
    }

    if (state.bots_open()) {
        state.bots_open() = false;
        return true;
    }

    if (state.admin_modal_open()) {
        state.admin_modal_open() = false;
        state.admin_password().clear();
        return true;
    }

    if (state.kick_modal_open()) {
        state.kick_modal_open() = false;
        return true;
    }

    if (state.broadcast_modal_open()) {
        state.broadcast_modal_open() = false;
        state.broadcast_text().clear();
        return true;
    }

    if (play_menu_open(state)) {
        state.close_menus();
        return true;
    }

    return game.close_play_layers();
}

bool play_view::on_action(core::game &game) {
    if (game.play_view() != this) {
        return false;
    }

    play_view &state = *this;
    play::room *escape_room = game.active_play_room();

    // An admin's playback owns the room until it ends, so Escape must not hide
    // the window that carries its Stop control; it still folds an expanded
    // option panel first, the way it does everywhere else. Every other player
    // keeps the ordinary Escape path that opens the return-to-menu prompt.
    if (state.script_open() && escape_room != nullptr &&
        escape_room->admin_logged && escape_room->script.active) {
        if (state.script_teleport_dropdown_open()) {
            state.script_teleport_dropdown_open() = false;
        }

        return true;
    }

    // An expanded option panel is the topmost layer of its dialog, so Escape
    // folds it instead of closing the dialog behind it.
    if (state.close_script_layers()) {
        return true;
    }

    return state.close_panel_layers(game);
}

void play_view::draw_play_menus(core::game &game, frame &frame) {
    play_view &state = *this;

    if (game.active_play_room() == nullptr) {
        return;
    }

    // A playback takes every control away from the players: the menus, the
    // chat row and the status line wait for the script to end. The dialog box
    // draws the observer way and so takes no pointer input by itself, yet it
    // must keep its scroll, so a long line stays readable past the fixed
    // height.
    if (game.active_play_room()->script.active) {
        state.close_menus();
        state.draw_play_dialog(game, frame);
        return;
    }

    {
        std::optional<input_block> guard;

        if (play_layers_visible(state)) {
            guard.emplace(frame);
        }

        state.draw_play_dialog(game, frame);

        if (!play_chat_blocked(state)) {
            state.draw_hud(game, frame);
        }
    }

    state.draw_play_status(game, frame);
    state.draw_play_options(game, frame);
}
} // namespace manotete::game::ui
