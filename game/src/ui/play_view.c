#include "manotete/game/ui/play_view.h"

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_items_backpack.h"
#include "manotete/game/ui/play_menus.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_shared.h"

static bool play_close_script_layers(mano_play_view_state_t *s) {
    if (s->script_panel.add_open && s->script_panel.dropdown_open) {
        s->script_panel.dropdown_open = false;
        return true;
    }

    if (s->script_panel.open && s->script_panel.teleport_dropdown_open) {
        s->script_panel.teleport_dropdown_open = false;
        return true;
    }

    if (s->script_panel.add_open) {
        s->script_panel.add_open = false;
        mano_play_text_clear(&s->script_panel.add_choice);
        s->script_panel.dropdown_open = false;
        return true;
    }

    if (s->script_panel.remove_open) {
        s->script_panel.remove_open = false;
        return true;
    }

    if (s->script_panel.open) {
        s->script_panel.open = false;
        s->script_panel.teleport_dropdown_open = false;
        return true;
    }

    return false;
}

static bool play_close_panel_layers(mano_play_view_t *view, mano_game_t *game) {
    mano_play_view_state_t *s = mano_play_view_state(view);

    if (s->backpack.give_open) {
        mano_play_items_backpack_close_give(&s->backpack);
        return true;
    }

    if (s->backpack.open) {
        mano_play_items_backpack_close(&s->backpack);
        return true;
    }

    if (s->bots_add_open) {
        s->bots_add_open = false;
        return true;
    }

    if (s->bots_open) {
        s->bots_open = false;
        return true;
    }

    if (s->admin_modal_open) {
        s->admin_modal_open = false;
        mano_play_text_clear(&s->admin_password);
        return true;
    }

    if (s->kick_modal_open) {
        s->kick_modal_open = false;
        return true;
    }

    if (s->broadcast_modal_open) {
        s->broadcast_modal_open = false;
        mano_play_text_clear(&s->broadcast_text);
        return true;
    }

    if (mano_play_menu_open(view)) {
        mano_play_view_close_menus(view);
        return true;
    }

    return mano_game_close_play_layers(game);
}

void mano_play_view_refresh_notices(mano_play_view_t *view,
                                    const mano_game_t *game) {
    mano_play_notices_view_refresh(&mano_play_view_state(view)->notices_view,
                                   game);
}

void mano_play_view_close_menus(mano_play_view_t *view) {
    mano_play_menus_close(&mano_play_view_state(view)->menus);
}

bool mano_play_view_close_layers(mano_play_view_t *view,
                                 const mano_game_t *game) {
    bool open = false;

    for (size_t index = 0U; index < MANO_PLAY_LAYER_RULE_COUNT; ++index) {
        const mano_play_layer_rule_t *rule = &MANO_PLAY_LAYER_RULES[index];

        if (rule->kind == MANO_PLAY_LAYER_MODAL) {
            continue;
        }

        if (mano_play_view_layer_open(view, index)) {
            open = true;
        }

        mano_play_view_layer_close(view, index);
    }

    mano_play_text_clear(&mano_play_view_state(view)->admin_password);
    (void)game;
    return open;
}

bool mano_play_view_on_action(mano_play_view_t *view, const mano_game_t *game) {
    if (mano_game_play_view(game) != view) {
        return false;
    }

    mano_play_view_state_t *s = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    // An admin's playback owns the room until it ends, so Escape must not hide
    // the window that carries its Stop control; it still folds an expanded
    // option panel first, the way it does everywhere else.
    if (s->script_panel.open && room != NULL && room->admin_logged &&
        room->script.active) {
        if (s->script_panel.teleport_dropdown_open) {
            s->script_panel.teleport_dropdown_open = false;
        }

        return true;
    }

    if (play_close_script_layers(s)) {
        return true;
    }

    return play_close_panel_layers(view, game);
}

void mano_play_view_draw_play_menus(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame) {
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    // A playback takes every control away from the players: the menus, the
    // chat row and the status line wait for the script to end.
    if (room->script.active) {
        mano_play_view_close_menus(view);
        mano_play_view_draw_play_dialog(view, game, frame);
        return;
    }

    {
        mano_input_block_t *guard = NULL;

        if (mano_play_layers_visible(view)) {
            guard = mano_input_block_create(frame);
        }

        mano_play_view_draw_play_dialog(view, game, frame);

        if (!mano_play_chat_blocked(view)) {
            mano_play_view_draw_hud(view, game, frame);
        }

        mano_input_block_destroy(guard);
    }

    mano_play_view_draw_play_status(view, game, frame);
    mano_play_view_draw_play_options(view, game, frame);
}
