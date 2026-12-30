#ifndef MANO_GAME_UI_LOBBY_JOIN_PANEL_TYPES_H
#define MANO_GAME_UI_LOBBY_JOIN_PANEL_TYPES_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;

typedef struct mano_game mano_game_t;

typedef struct mano_join_state mano_join_state_t;

typedef struct mano_session mano_session_t;

/// Which panel the join screen shows while a session is pending.
typedef enum mano_lobby_join_variant {
    MANO_LOBBY_JOIN_VARIANT_FORM = 0,
    MANO_LOBBY_JOIN_VARIANT_CONNECTING,
    MANO_LOBBY_JOIN_VARIANT_PREVIEW,
    MANO_LOBBY_JOIN_VARIANT_FAILED
} mano_lobby_join_variant_t;

/// Two side-by-side button boxes, bundled because two adjacent rects can
/// silently trade places at a call site.
typedef struct mano_lobby_join_button_pair {
    mano_rect_t first;
    mano_rect_t second;
} mano_lobby_join_button_pair_t;

#endif // MANO_GAME_UI_LOBBY_JOIN_PANEL_TYPES_H
