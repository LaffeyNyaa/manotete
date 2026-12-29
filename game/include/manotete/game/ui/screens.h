#ifndef MANO_GAME_UI_SCREENS_H
#define MANO_GAME_UI_SCREENS_H

#include <stdbool.h>

typedef struct mano_game mano_game_t;

/// Whether a blocking overlay owns the input, so the screen below takes none.
bool mano_overlay_blocking(const mano_game_t *game);

#endif // MANO_GAME_UI_SCREENS_H
