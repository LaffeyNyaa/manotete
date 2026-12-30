#ifndef MANO_GAME_UI_STATE_JOIN_TYPES_H
#define MANO_GAME_UI_STATE_JOIN_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/online_api_dialog_types.h"

/// State of the join screen and its saved-server dialogs.
typedef struct mano_join_state {
    int variant;
    mano_fade_t fade;
    size_t selected;
    bool refreshed;
    bool leave_pending;
    float click_timer;
    bool has_click_index;
    size_t click_index;
    mano_fade_t add_modal;
    mano_text_buffer_t add_address;
    char *add_error;
    bool add_focus;
    mano_fade_t delete_modal;
    size_t delete_index;
    char *delete_text;
} mano_join_state_t;

/// State of the new-game screen and its online configuration dialogs.
typedef struct mano_new_game_state {
    mano_online_api_state_t online;
    bool synced;
    mano_text_buffer_t room_text;
    mano_text_buffer_t password_text;
    mano_text_buffer_t capacity_text;
    mano_text_buffer_t port_text;
    bool maps_ready;
    mano_fade_t maps_fade;
    bool role_add_open;
    int role_add_index;
    bool role_add_dropdown_open;
    mano_fade_t role_list_modal;
    mano_fade_t role_add_modal;
    bool role_list_cancelled;
    bool floor_open;
} mano_new_game_state_t;

typedef struct mano_role_grid_cache mano_role_grid_cache_t;

/// State of the role picker shown after reaching a room.
typedef struct mano_role_select_state {
    float scroll;
    mano_role_grid_cache_t *cache;
} mano_role_select_state_t;

#endif // MANO_GAME_UI_STATE_JOIN_TYPES_H
