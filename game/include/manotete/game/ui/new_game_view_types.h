#ifndef MANO_GAME_UI_NEW_GAME_VIEW_TYPES_H
#define MANO_GAME_UI_NEW_GAME_VIEW_TYPES_H

#include <stdbool.h>

/// Derived readiness and selection flags of the new-game page.
typedef struct mano_new_game_page_flags {
    bool modal_open;
    bool assets_ready;
    bool map_selected;
    bool map_has_scenes;
    bool ready;
    float reveal;
} mano_new_game_page_flags_t;

#endif // MANO_GAME_UI_NEW_GAME_VIEW_TYPES_H
