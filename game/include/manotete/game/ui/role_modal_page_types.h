#ifndef MANO_GAME_UI_ROLE_MODAL_PAGE_TYPES_H
#define MANO_GAME_UI_ROLE_MODAL_PAGE_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/core/lobby_form_types.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form_types.h"

/// The state of the role-list modal and the nested add-role dialog.
typedef struct mano_role_modal_state {
    bool role_list_open;
    bool role_list_cancelled;
    mano_fade_t role_list_modal;
    bool role_add_open;
    mano_dropdown_state_t role_add_choice;
    mano_fade_t role_add_modal;
} mano_role_modal_state_t;

/// Shared column metrics one role row draws against.
typedef struct mano_role_row_layout {
    float name_width;
    float rows_top;
    float width;
    float opacity;
} mano_role_row_layout_t;

#endif // MANO_GAME_UI_ROLE_MODAL_PAGE_TYPES_H
